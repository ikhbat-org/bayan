#!/bin/bash
# Builds and runs each C driver under runtime/tests/ against bayan-rt.c, with no .NET. The build lines and pass
# conditions follow the C# tests at tag csharp-final (RuntimeNativeTests, StdPathTests, L005RunBatchTests). It is the check: of
# laws L005 and L026.
# Compiler: $CC, else cc, else zig cc. Exits non-zero when any file fails.
# BAYAN_RT_CASES overrides the fixture directory (tests/cases).
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
rt="$root/runtime"

if [ -n "$CC" ]; then cc=($CC)
elif command -v cc >/dev/null 2>&1; then cc=(cc)
elif command -v zig >/dev/null 2>&1; then cc=(zig cc)
else echo "no C compiler: set CC, or install cc or zig" >&2; exit 2
fi

case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) windows=1; lib=-lshell32 ;;
    Linux) windows=0; lib="-lm -ldl" ;;
    *) windows=0; lib=-lm ;;
esac

# The thread fiber backend (BYN_FIBER_THREAD, bayan-rt.h: Fil-C or -DBYN_FIBER_FORCE_THREAD in $CC) keeps no stack cache
# and has no guard address of its own: the fiber tests then expect cache counts of 0, cache-none->0, and the thread guard line.
thread=0
printf '#include "bayan-rt.h"\n#ifdef BYN_FIBER_THREAD\nbyn_fiber_thread_backend\n#endif\n' |
    "${cc[@]}" -E -I "$rt" -x c - 2>/dev/null | grep -qx byn_fiber_thread_backend && thread=1
cached=16; cache_state=kept
if [ $thread = 1 ]; then cached=0; cache_state=none; fi

# Linux ASan with high address-randomization entropy (vm.mmap_rnd_bits 32, kernel 6.5+; wp1 WSL 6.18) can loop forever on
# "AddressSanitizer:DEADLYSIGNAL": 11 of 40 runs of assert-diff-asan hung on wp1 (2026-12-11), 0 of 40 under `setarch -R`.
# The sanitized runs go through `asanrun`, which turns randomization off where setarch can.
norand=0
[ "$(uname -s)" = Linux ] && setarch "$(uname -m)" -R true 2>/dev/null && norand=1
asanrun() {
    if [ $norand = 1 ]; then setarch "$(uname -m)" -R "$@"; else "$@"; fi
}

mkdir -p "$root/tmp"
work=$(mktemp -d "$root/tmp/rt-tests.XXXXXX") || exit 2
pathcwd=$(mktemp -d "${TMPDIR:-/tmp}/rt-path.XXXXXX") || exit 2
trap 'chmod -R u+rwx "$work" 2>/dev/null; rm -rf "$work" "$pathcwd"' EXIT

pass=0; fail=0; skipped=0

ok() { echo "ok $1"; pass=$((pass + 1)); }
bad() { echo "FAIL $1${2:+: $2}"; fail=$((fail + 1)); }
skip() { echo "skip $1: $2"; skipped=$((skipped + 1)); }

hex() { printf '%s' "$1" | od -An -tx1 | tr -d ' \n'; }

# build <name> [runtime.c]: compiles tests/<name>.c with the runtime into $work/<name>.exe.
build() {
    "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -I "$rt" \
        "$here/$1.c" "${2:-$rt/bayan-rt.c}" -o "$work/$1.exe" $lib >"$work/$1.build" 2>&1
}

# check <name> <expected-stdout>: the driver exits 0 and prints exactly the expected text.
check() {
    local name=$1.c
    build "$1" || { bad "$name" "build failed: $(cat "$work/$1.build")"; return; }
    "$work/$1.exe" >"$work/$1.out" 2>"$work/$1.err" || { bad "$name" "exit $?"; return; }
    tr -d '\r' <"$work/$1.out" >"$work/$1.lf"
    printf '%s' "$2" >"$work/$1.want"
    cmp -s "$work/$1.lf" "$work/$1.want" && ok "$name" || bad "$name" "unexpected output: $(cat "$work/$1.lf")"
}

# batch-cmdline.c: Windows cmd.exe command lines (and refusals), printed on every OS.
want='cmd.exe /d /e:ON /v:OFF /s /c "".\echo.cmd" "a b""
cmd.exe /d /e:ON /v:OFF /s /c "".\echo.cmd" """
refused
refused
cmd.exe /d /e:ON /v:OFF /s /c "".\echo.cmd" "^&|<>()!""
cmd.exe /d /e:ON /v:OFF /s /c "".\echo.cmd" "a\""
refused
refused
refused
cmd.exe /d /e:ON /v:OFF /s /c ""C:\dir\X.CMD" "a""
cmd.exe /d /e:ON /v:OFF /s /c ""./run.Bat" "a""
refused
refused
refused
cmd.exe /d /e:ON /v:OFF /s /c "".\x.bat" "a""
cmd.exe /d /e:ON /v:OFF /s /c ""C:\x\y.cmd" "a""
cmd.exe /d /e:ON /v:OFF /s /c "".\echo.cmd" "x" "y z""
cmd.exe /d /e:ON /v:OFF /s /c "".\echo.cmd""
refused
'
check batch-cmdline "$want"

# Frozen oracle fixtures (T24b): tests/cases/<os>/<name>.in is fed on stdin to <name>-cases.c and its stdout must equal
# <name>.expected byte for byte. Each `.in` field is hex; `@CWD@` at the start of a field stands for the hex of the directory
# the driver runs in ($work, the directory this script switches to). A missing fixture for this OS is a failure, not a skip.
cases="${BAYAN_RT_CASES:-$here/cases}"
case "$(uname -s)" in
    Darwin) os=macos ;;
    Linux) os=linux ;;
    MINGW*|MSYS*|CYGWIN*) os=windows ;;
    *) os=$(uname -s) ;;
esac
cd "$work" || exit 2
if [ $windows = 1 ]; then cwdhex=$(hex "$(pwd -W)"); else cwdhex=$(hex "$(pwd -P)"); fi
for name in batch-cmdline path-relative; do
    fx="$cases/$os/$name"
    if ! build "$name-cases"; then bad "$name-cases.c" "build failed: $(cat "$work/$name-cases.build")"
    elif [ ! -f "$fx.in" ] || [ ! -f "$fx.expected" ]; then bad "$name-cases.c" "no fixture $fx.{in,expected}"
    else
        sed "s/@CWD@/$cwdhex/g" "$fx.in" | "$work/$name-cases.exe" 2>&1 | tr -d '\r' >"$work/$name.out"
        rc=${PIPESTATUS[1]}
        if [ $rc -eq 0 ] && cmp -s "$work/$name.out" "$fx.expected"; then ok "$name-cases.c"
        else bad "$name-cases.c" "exit $rc, output differs from $fx.expected"; fi
    fi
done

# Spec 019 T26 fixtures (StdEnvTests, StdFsTests, StdPathTests rows exported at 3e54b7e91 on macOS and at 08b3f29b0 on Windows, wp1):
# tests/cases/<os>/<case>.in is replayed through the runtime by the family's driver and its stdout must equal <case>.expected; the
# path drivers' `--unmask` first turns the working-directory markers of the expected file into this directory's hex. An expected
# `panic <hex>` (.NET threw) wants a non-zero exit, no stdout and `panic: <message>` as the first stderr line. std-fs-cases.c builds its
# tree under $work/<case>.root with umask 022 and the fixture's modes, so the modes it prints are set, not the host's. The
# short-names row replays through path-relative-cases.c, as StdPathTests does. Windows-only rows are skipped elsewhere and the invalid
# UTF-8 row (raw bytes set through /bin/sh) on Windows. On Windows the drivers run without the `_` that bash exports (the export's
# process had none), and std-fs-cases.c exits 3 with a `skip: ` line when the fixture's links need a symlink privilege this account
# lacks, which is a skip. Linux has no export yet, so there a missing fixture is a skip; on macOS and Windows it is a failure.
# std-path-cases.c unmasks and replays in $pathcwd, a temporary directory outside the checkout: its rows from rooted names (`\a`)
# hold the export's working directory only where that directory's first component is none of them, and a checkout can start with
# one (hosted Windows checks out at D:\a\...). On Windows it is entered by its long name, as a short one (RUNNER~1) in the working
# directory would expand in .NET's results but not in the markers.
[ $windows = 0 ] || pathcwd=$(cygpath -ml "$pathcwd")
: >"$work/none.c"
for name in std-env-get-matches-dotnet std-env-invalid-utf8-value-matches-dotnet std-fs-file-exists-matches-dotnet \
    std-fs-io-remove-matches-dotnet std-fs-io-create-directory-matches-dotnet std-fs-io-remove-directory-matches-dotnet \
    std-fs-io-create-directory-extended-path-matches-dotnet std-fs-rename-matches-dotnet std-fs-copy-matches-dotnet \
    std-path-each-function-matches-dotnet std-path-case-tables-match-dotnet std-path-full-path-panics-where-dotnet-throws-space \
    std-path-short-names-expand-as-dotnet; do
    fx="$cases/$os/$name"
    case $name in
        std-env-*) drv=std-env-cases ;;
        std-fs-*) drv=std-fs-cases ;;
        std-path-case-tables-*) drv=std-path-case-tables-cases ;;
        std-path-short-names-*) drv=path-relative-cases ;;
        *) drv=std-path-cases ;;
    esac
    # The Windows fixtures hold what wp1 saw: each-function's drive results are literal C: (run with $work on C:; on another drive
    # std-path-cases.c trades that drive's letter with C in its arguments and results, so the rows read as on C:), short-names
    # needs C:\Program Files as PROGRA~1 (8.3 names on) and no NOPE~1, and case-tables matches the runtime's `_WIN32` tables as
    # .NET 10.0.404 generated them.
    case $name in
        *-extended-path-*|std-path-short-names-*) [ $os = windows ] || { skip "$drv.c $name" "Windows only"; continue; } ;;
        std-env-invalid-utf8-*) [ $os != windows ] || { skip "$drv.c $name" "POSIX only"; continue; } ;;
    esac
    if [ ! -f "$fx.in" ] || [ ! -f "$fx.expected" ]; then
        if [ $os = macos ] || [ $os = windows ]; then bad "$drv.c $name" "no fixture $fx.{in,expected}"; else skip "$drv.c $name" "no $os export"; fi
        continue
    fi
    if [ ! -f "$work/$drv.exe" ]; then
        if [ $drv = std-path-case-tables-cases ]; then build $drv "$work/none.c"; else build $drv; fi ||
            { bad "$drv.c $name" "build failed: $(cat "$work/$drv.build")"; continue; }
    fi
    if [ $drv = std-path-cases ]; then cd "$pathcwd" || exit 2; "$work/$drv.exe" --unmask <"$fx.expected" | tr -d '\r' >"$work/$name.want"
    else cp "$fx.expected" "$work/$name.want"; fi
    run=()
    [ $os != windows ] || run=(env -u _)
    "${run[@]}" "$work/$drv.exe" "$(pwd -P)/$name.root" <"$fx.in" 2>"$work/$name.err" | tr -d '\r' >"$work/$name.out"
    rc=${PIPESTATUS[0]}
    cd "$work" || exit 2
    if [ $os = windows ] && [ $rc -eq 3 ] && grep -q '^skip: ' "$work/$name.err"; then
        skip "$drv.c $name" "$(sed -n 's/^skip: //p' "$work/$name.err" | head -n 1 | tr -d '\r')"
        continue
    fi
    panic=$(sed -n 's/^panic \([0-9a-f]*\)$/\1/p' "$work/$name.want")
    if [ -n "$panic" ]; then
        got=$(head -n 1 "$work/$name.err" | tr -d '\r')
        if [ $rc -ne 0 ] && [ ! -s "$work/$name.out" ] && [ "$(hex "$got")" = "$(hex 'panic: ')$panic" ]; then ok "$drv.c $name"
        else bad "$drv.c $name" "exit $rc, want the panic of $fx.expected, got stderr: $(echo "$got" | cut -c1-80)"; fi
    elif [ $rc -eq 0 ] && cmp -s "$work/$name.out" "$work/$name.want"; then ok "$drv.c $name"
    elif [ $rc -ne 0 ] && [ -s "$work/$name.err" ]; then bad "$drv.c $name" "exit $rc: $(head -n 1 "$work/$name.err" | tr -d '\r' | cut -c1-200)"
    else
        line=$(cmp "$work/$name.out" "$work/$name.want" 2>&1 | sed -n 's/.*line \([0-9]*\).*/\1/p')
        if [ -n "$line" ]; then
            bad "$drv.c $name" "exit $rc, $name.expected line $line: want $(sed -n "${line}p" "$work/$name.want" | cut -c1-80), got $(sed -n "${line}p" "$work/$name.out" | cut -c1-80)"
        else bad "$drv.c $name" "exit $rc, output differs from $fx.expected in length: $(head -c 200 "$work/$name.err")"; fi
    fi
done

# io-run-posix.c
if [ $windows = 1 ]; then skip io-run-posix.c "POSIX only"
else
    check io-run-posix "left group: 11 in time 1
left group with helper: 11 in time 1 child gone 1
longest timeout: 0 code 0
deleted directory: 0 code 0
deleted directory, empty PATH entry: 0 code 0
"
fi

# io-run-threads.c: runs from several threads (inherited pipe ends, group slots, SIGPIPE)
if [ $windows = 1 ]; then skip io-run-threads.c "POSIX only"
else
    check io-run-threads "pipes: failed 0 inherited 0
groups: failed 0 listed 12 left 0
input: failed 0
blocked: survived 0
no streams: exit 0
interrupt: signal 2 started yes alive 0
"
fi

# interrupt.c (spec 029 T5, T6): interrupt forwarding, POSIX only; the PR_SET_PDEATHSIG line is Linux only. Then the
# timed-out-unreaped check, against a runtime whose SIGKILL on the timeout path always fails (the child stays unreaped).
if [ $windows = 1 ]; then skip interrupt.c "POSIX only"
else
    want='ok depth table
ok SIGINT forwarded
ok SIGTERM forwarded
ok SIGHUP forwarded
ok SIGQUIT forwarded
ok child depth 1
ok ignored signal killed after the grace
ok grace at depth 3
ok grace at depth 5
ok grace at depth 6
ok second signal kills at once
ok leader reaped elsewhere
ok inherited SIGINT ignore stays
ok finished child, empty list
'
    [ "$(uname -s)" != Linux ] || want="${want}ok SIGKILL parent takes its timed child
"
    check interrupt "${want}ok runGroup child gets SIGTERM
"
    kill9='int group = kill(-pid, SIGKILL), self = kill(pid, SIGKILL);'
    if [ "$(grep -cF "$kill9" "$rt/bayan-rt.c")" != 1 ]; then bad "interrupt.c unreaped" "no single timeout SIGKILL line to replace"
    else
        mkdir -p "$work/unreaped"
        cp "$rt/bayan-rt.h" "$work/unreaped/"
        awk -v t="$kill9" '{ i = index($0, t); if (i) $0 = substr($0, 1, i - 1) "int group = -1, self = -1;" substr($0, i + length(t)); print }' "$rt/bayan-rt.c" >"$work/unreaped/bayan-rt.c"
        if "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -I "$work/unreaped" "$here/interrupt.c" "$work/unreaped/bayan-rt.c" \
            -o "$work/interrupt-unreaped.exe" $lib >"$work/interrupt-unreaped.build" 2>&1; then
            "$work/interrupt-unreaped.exe" unreaped >"$work/iu.out" 2>/dev/null
            rc=$?
            out=$(cat "$work/iu.out")
            if [ $rc -eq 0 ] && [ "$out" = "ok timed out unreaped, empty list" ]; then ok "interrupt.c unreaped"
            else bad "interrupt.c unreaped" "exit $rc: $out"; fi
        else bad "interrupt.c unreaped" "build failed: $(cat "$work/interrupt-unreaped.build")"; fi
    fi
fi

# interrupt-windows.c (spec 029 T6): a timed child's Job object ends its grandchild with the parent, and the child sees
# BAYAN_INTERRUPT_DEPTH 1. Windows only.
if [ $windows = 0 ]; then skip interrupt-windows.c "Windows only"
else check interrupt-windows "ok child depth 1
ok grandchild ends with the parent
"
fi

# wait-status.c: a real SIGKILL status exists on POSIX only.
want="failed raw 0: 5 code -1 detail -1
query failed raw 259: 5 code -1 detail -1
failed raw 259: 5 code -1 detail -1
timed out: 11 code -1 detail -1
"
[ $windows = 1 ] || want="${want}signaled: 10 code -1 detail 9
"
check wait-status "${want}exit 3: 0 code 3 detail -1
"

check zero-resize "hex 0, zero-byte requests 0
"
check strbuf-grow "cap 128, taken text unchanged 1, old blocks handed back 0
"
check strbuf-temp "cap 128, text intact 1, resizes 4, old blocks handed back 3
released 1, twice and empty ok 1
"
check sort-wide "size 104, sorted 1, stable 1, payload intact 1
"

check io-read-some 'stdout: "reply/#"
short: err 0 got 3 "hel"
rest: err 0 got 2 "lo"
more: err 0 got 3 "xyz"
end: err 0 got 0 ""
closed: failed 1 got -1
'

# io-read-release.c: the heap is measured on macOS and glibc 2.33+ only; elsewhere the driver prints "unsupported".
mkdir -p "$work/io"
if build io-read-release; then
    "$work/io-read-release.exe" "$work/io/invalid.bin" "$work/io" >"$work/irr.out" 2>"$work/irr.err"
    rc=$?
    tr -d '\r' <"$work/irr.out" >"$work/irr.lf"
    out=$(cat "$work/irr.lf")
    # "unsupported" comes only from a build whose libc has no heap probe (the driver picks it at compile time), so it
    # is a skip whatever the host: a static musl build (zig cc -target x86_64-linux-musl) runs on a glibc Linux too.
    if [ $rc -ne 0 ]; then bad io-read-release.c "exit $rc"
    elif [ "$out" = "file 3 leaked 0, stdin 3 leaked 0, dir failed 1 leaked 0, dir stdin failed 1 leaked 0" ]; then ok io-read-release.c
    elif [ "$out" = unsupported ]; then
        skip io-read-release.c "no heap introspection in this build's libc"
    else bad io-read-release.c "unexpected output: $out"; fi
else bad io-read-release.c "build failed: $(cat "$work/io-read-release.build")"; fi

# io-read-presize.c: a 1.5 MiB file is read into one buffer of its size (spec 019 T44a, golden-bound on macOS).
if build io-read-presize; then
    "$work/io-read-presize.exe" "$work/io/presize.bin" >"$work/irp.out" 2>"$work/irp.err"
    rc=$?
    out=$(tr -d '\r' <"$work/irp.out")
    if [ $rc -ne 0 ]; then bad io-read-presize.c "exit $rc"
    elif [ "$out" = "file 0 resizes 1 same 1" ]; then ok io-read-presize.c
    else bad io-read-presize.c "unexpected output: $out"; fi
else bad io-read-presize.c "build failed: $(cat "$work/io-read-presize.build")"; fi

# bayan-rt.c itself compiles with no unused static function on this OS (todo LOW 011 P2 fix 2: the path case helpers that
# only ignore-case platforms call). The case-table driver includes bayan-rt.c and calls them on every OS.
if "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -Werror=unused-function -c "$rt/bayan-rt.c" -o "$work/rt-unused.o" \
    >"$work/rt-unused.log" 2>&1; then ok bayan-rt.c-unused-function
else bad bayan-rt.c-unused-function "$(grep -m1 'unused' "$work/rt-unused.log")"; fi

# io-remove-erofs.c (todo LOW 012 T20 review r1): on a read-only file system a missing path is no error, as .NET's Unix
# DeleteFile. The driver stubs unlink to fail with EROFS.
if [ $windows = 1 ]; then skip io-remove-erofs.c "POSIX only"
else
    check io-remove-erofs "missing 0
missing-parent 0
missing-trailing 0
present 5
directory 5
dangling-link 5
ok
"
fi

# xattr-list.c: byn_fs_xattr_list leaves an empty list behind an error (a NUL in the path, a missing path).
if build xattr-list; then
    "$work/xattr-list.exe" >"$work/xattr-list.out" 2>"$work/xattr-list.err"
    rc=$?
    out=$(tr -d '\r' <"$work/xattr-list.out")
    if [ $rc -eq 0 ] && [ "$out" = "ok" ]; then ok xattr-list.c
    else bad xattr-list.c "exit $rc: $out"; fi
else bad xattr-list.c "build failed: $(cat "$work/xattr-list.build")"; fi

# fs-size.c: the size of a 12345-byte file, and notFound (code 1) for a missing path.
if build fs-size; then
    "$work/fs-size.exe" "$work/io/size.bin" >"$work/fsz.out" 2>"$work/fsz.err"
    rc=$?
    out=$(tr -d '\r' <"$work/fsz.out")
    want='file 0 size 12345
missing 1 size -1'
    if [ $rc -ne 0 ]; then bad fs-size.c "exit $rc"
    elif [ "$out" = "$want" ]; then ok fs-size.c
    else bad fs-size.c "unexpected output: $out"; fi
else bad fs-size.c "build failed: $(cat "$work/fs-size.build")"; fi

# cov-flush.c: a panic aborts the program (non-zero exit) after the coverage flush printed its line.
if build cov-flush; then
    bash -c '"$0"; exit $?' "$work/cov-flush.exe" >"$work/cov.out" 2>/dev/null
    rc=$?
    tr -d '\r' <"$work/cov.out" >"$work/cov.lf"
    printf 'flushed\n' >"$work/cov.want"
    if [ $rc -ne 0 ] && cmp -s "$work/cov.lf" "$work/cov.want"; then ok cov-flush.c
    else bad cov-flush.c "exit $rc: $(cat "$work/cov.lf")"; fi
else bad cov-flush.c "build failed: $(cat "$work/cov-flush.build")"; fi

check runtime-properties "ok
"

# executable-path.c: byn_rt_executable_path names the driver itself, as an absolute path.
check executable-path "ok
"

# runtime-version.c: BYN_RUNTIME_VERSION has a row of the built-in error codes it was given with, and they are today's.
check runtime-version "ok
"

# extern-layout.c (spec §18): the emitted `@cLayout` struct text has div_t's, ldiv_t's and timespec's size, alignment and offsets.
check extern-layout "ok
"

# rt-internal.c: the cpu count, the exclusive create, a lock a child holds refusing the parent, an unknown statfs type.
check rt-internal "ok
"

# memory-limit.c (plan 033): $BAYAN_MAX_MEMORY values as bytes, malformed ones as the 4 GiB default; a positive footprint;
# plan 036: Memory.setLimit over $BAYAN_MAX_MEMORY over the baked memoryLimit over 4 GiB.
want='4G|4294967296 1
64m|67108864 1
1024|1024 1
0|0 1
12X|4294967296 0
|4294967296 1
2k|2048 1
1g|1073741824 1
G|4294967296 0
-1|4294967296 0
4GB|4294967296 0
 4G|4294967296 0
9223372036854775807|9223372036854775807 1
9223372036854775808|4294967296 0
8589934591G|9223372035781033984 1
8589934592G|4294967296 0
null|4294967296 1
footprint positive 1
default 4294967296
baked 1073741824
baked off 0
empty env, baked 1073741824
env over baked 67108864
env 0 over baked 0
malformed env, baked 1073741824
setLimit over env 33554432 by call 1
setLimit 0 0
interned past the limit 1
'
if build memory-limit "$work/none.c"; then
    "$work/memory-limit.exe" >"$work/memory-limit.out" 2>"$work/memory-limit.err"
    rc=$?
    out=$(tr -d '\r' <"$work/memory-limit.out")
    if [ $rc -eq 0 ] && [ "$out
" = "$want" ]; then ok memory-limit.c
    else bad memory-limit.c "exit $rc: $out"; fi
else bad memory-limit.c "build failed: $(cat "$work/memory-limit.build")"; fi

# strbuf-limits.c: StrBuf capacity arithmetic at its limits (numbers only, nothing large is allocated) and in-place
# growth of a block nothing viewed. It calls a static function, so it includes bayan-rt.c and is built alone.
if build strbuf-limits "$work/none.c"; then
    "$work/strbuf-limits.exe" >"$work/strbuf-limits.out" 2>"$work/strbuf-limits.err"
    rc=$?
    out=$(tr -d '\r' <"$work/strbuf-limits.out")
    if [ $rc -eq 0 ] && [ "$out" = "ok" ]; then ok strbuf-limits.c
    else bad strbuf-limits.c "exit $rc: $out"; fi
else bad strbuf-limits.c "build failed: $(cat "$work/strbuf-limits.build")"; fi

# file-bounds.c: byn_file_write and byn_file_read_at refuse a write past INT64_MAX and a negative offset, and the file times
# saturate at the int64 nanosecond range. It reaches the runtime's private parts, so it includes bayan-rt.c and is built alone.
if build file-bounds "$work/none.c"; then
    "$work/file-bounds.exe" >"$work/file-bounds.out" 2>"$work/file-bounds.err"
    rc=$?
    out=$(tr -d '\r' <"$work/file-bounds.out")
    if [ $rc -eq 0 ] && [ "$out" = "ok" ]; then ok file-bounds.c
    else bad file-bounds.c "exit $rc: $out"; fi
else bad file-bounds.c "build failed: $(cat "$work/file-bounds.build")"; fi

# fs-entries-kind.c: a Windows entry's kind from its attributes and reparse tag, and a byte count past INT64_MAX
# saturating. It reaches the runtime's private parts, so it includes bayan-rt.c and is built alone.
if build fs-entries-kind "$work/none.c"; then
    "$work/fs-entries-kind.exe" >"$work/fs-entries-kind.out" 2>"$work/fs-entries-kind.err"
    rc=$?
    out=$(tr -d '\r' <"$work/fs-entries-kind.out")
    if [ $rc -eq 0 ] && [ "$out" = "ok" ]; then ok fs-entries-kind.c
    else bad fs-entries-kind.c "exit $rc: $out"; fi
else bad fs-entries-kind.c "build failed: $(cat "$work/fs-entries-kind.build")"; fi

# fs-entries-bulk.c (macOS; elsewhere it only prints ok): `Fs.entries` read in bulk gives what one fstatat per name gives. It
# reaches the runtime's private parts, so it includes bayan-rt.c and is built alone.
if build fs-entries-bulk "$work/none.c"; then
    "$work/fs-entries-bulk.exe" >"$work/fs-entries-bulk.out" 2>"$work/fs-entries-bulk.err"
    rc=$?
    out=$(tr -d '\r' <"$work/fs-entries-bulk.out")
    if [ $rc -eq 0 ] && [ "$out" = "ok" ]; then ok fs-entries-bulk.c
    else bad fs-entries-bulk.c "exit $rc: $out"; fi
else bad fs-entries-bulk.c "build failed: $(cat "$work/fs-entries-bulk.build")"; fi

# uptime-clock.c: byn_uptime_now between two reads of the platform clock, never decreasing, and the macOS timebase scale.
check uptime-clock "ok
"

# fiber-switch.c (spec 027 T25): built at -O2, so the values it holds across switches sit in callee-saved registers.
want="trace a0 b0 a1 b1 a2 b2 a3 b3 a4 b4 c0 main-c-live d0 c-d-live d1 c-d-done c1 main-c-done
cache 0, after 40 destroyed $cached, after 16 created 0, after 16 destroyed $cached
"
if [ $windows = 1 ]; then want="${want}guard skipped: no fork on Windows; CreateFiberEx places the stack's guard page
"
elif [ $thread = 1 ]; then want="${want}guard: a thread's own, overflow faults
"
else want="${want}guard: first byte faults, last byte faults, byte above writable, overflow faults
"; fi
if "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O2 -g -DBYN_DEBUG -I "$rt" "$here/fiber-switch.c" "$rt/bayan-rt.c" \
    -o "$work/fiber-switch.exe" $lib >"$work/fiber-switch.build" 2>&1; then
    "$work/fiber-switch.exe" >"$work/fiber-switch.out" 2>"$work/fiber-switch.err"
    rc=$?
    out=$(tr -d '\r' <"$work/fiber-switch.out")
    if [ $rc -eq 0 ] && [ "$out" = "${want}ok" ]; then ok fiber-switch.c
    else bad fiber-switch.c "exit $rc: $out"; fi
else bad fiber-switch.c "build failed: $(cat "$work/fiber-switch.build")"; fi

# fiber-sched.c (spec 027 T26): yield order, fake-clock wake order, a real 10 ms sleep, per-fiber items, the cache.
check fiber-sched "yield a0 b0 a1 b1 a2 b2 a3 b3
sleep s10@10 e1@15 e2@15 e3@15 e4@15 e5@15 e6@15 s20@20 s30@30
cache after 20 finished $cached
ok
"

# sched-seed.c (spec 027, the interleaving fuzz): BAYAN_SCHED_SEED unset or empty is FIFO, one seed replays one order,
# seeds 1..5 give at least two, Io.Simulated still wakes in wake-time order. Built with ASan+UBSan and run with the leak
# check; a toolchain whose ASan has no leak check (Apple clang) runs it without one and says so as a skip (CC=a
# Homebrew or LLVM clang has one). Windows (MinGW, zig) has no ASan: there it runs unsanitized. So does a run whose caller
# sets BAYAN_RT_NO_ASAN to the reason its CC cannot add ASan (sanitize.sh --tsan).
seedwant='fifo 012345012345012345
simulated in wake-time order
ok'
if [ $windows = 1 ] || [ -n "${BAYAN_RT_NO_ASAN:-}" ]; then
    check sched-seed "$seedwant
"
    skip "sched-seed.c sanitizers" "${BAYAN_RT_NO_ASAN:-no ASan+UBSan on this Windows toolchain}"
elif "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -fsanitize=address,undefined \
        -fno-sanitize-recover=undefined -I "$rt" "$here/sched-seed.c" "$rt/bayan-rt.c" -o "$work/sched-seed.exe" $lib \
        >"$work/sched-seed.build" 2>&1; then
    ASAN_OPTIONS=detect_leaks=1:abort_on_error=0 asanrun "$work/sched-seed.exe" >"$work/sched-seed.out" 2>"$work/sched-seed.err"
    rc=$?
    if grep -q 'detect_leaks is not supported' "$work/sched-seed.err"; then
        skip "sched-seed.c leak check" "this ASan has none"
        ASAN_OPTIONS=detect_leaks=0:abort_on_error=0 asanrun "$work/sched-seed.exe" >"$work/sched-seed.out" 2>"$work/sched-seed.err"
        rc=$?
    fi
    out=$(tr -d '\r' <"$work/sched-seed.out")
    if [ $rc -eq 0 ] && [ "$out" = "$seedwant" ] && [ ! -s "$work/sched-seed.err" ]; then ok sched-seed.c
    else bad sched-seed.c "exit $rc: $out $(head -n 3 "$work/sched-seed.err")"; fi
else bad sched-seed.c "sanitized build failed: $(cat "$work/sched-seed.build")"; fi

# fiber-poll.c (spec 027 T27): the POSIX poll loop: pipe wake while another fiber yields, hang-up, child wait and the
# SIGCHLD handler, an unregistered child left alone, timer against descriptor, no spin after a wake, fd 0 flags. Windows is T28 (IOCP).
if [ $windows = 1 ]; then skip fiber-poll.c "POSIX only"
else
    check fiber-poll "pipe r-park w0 y0 w-write y1 r-got:x:1 y2 y3
hang-up 1, invalid fd error 1, negative fd error 1
handler default before 1, installed at registration 1
child exit 7
unregistered child left for waitpid 1, exit 3
race fd timer timer fd
idle wait spins 0
stdin flags kept 1
ok
"
fi

# fiber-iocp.c (spec 027 T28): the Windows completion-port loop: a cross-thread wake, timer order through the port
# wait, a child's exit code, overlapped pipe readiness and end of stream, cancel of parked child and pipe waits with no
# packet left behind, the stack cache.
if [ $windows = 0 ]; then skip fiber-iocp.c "Windows only"
else
    check fiber-iocp "wake slept woke
timers s10 e1 e2 s20 s30
child 0:3
pipe r-park w-write r-ready:1 r-got:x:1 w-close r-eof:4
bad-fds neg-err closed-err
cancel never 1, late 1, pipe 1:0, exit 7, packets left 0
after cancel late 3, never 5
cache within cap 1
ok
"
fi

# fiber-scope.c (spec 027 T29): the limit cap, first-failure cancel, wait-for-all, the outermost cancel target, the
# reserved cancel status, the stack cache; descriptor and child waits woken by a cancel on POSIX only (T28 for Windows);
# `.compute` children on a compute worker that end, are canceled and fail, on POSIX only (T295; worker threads beyond
# worker 0 are not on Windows yet, spec 027 P2W1-4).
parked="parked fails child-canceled child-again-canceled fd-canceled fd-again-canceled exit:7 watchdog
"
compute="compute ends status:0 arena-kept:1 result:built on a compute worker exit:0
compute canceled exit:0 fast:1 arena:0
compute fails exit:42 fast:1 arena:1 payload:failed on a compute worker
compute pool threads:2->0
"
[ $windows = 1 ] && parked= && compute=
check fiber-scope "limit max running 2, finished 5
first-failure B-fails@10 C-canceled@10 A-canceled@10 exit:42:B@10
wait-for-all child@10 child@20 child@30 exit@30
early again-canceled@0 exit@0
inner-then-outer C-target-outer P-exit-inner-canceled exit-outer-0
outer-then-inner C-target-outer P-exit-inner-canceled exit-outer-0
inner-only C-target-inner P-exit-inner-0 exit-outer-0
cancel status clashes 0, nonzero 1
${parked}cache after 21 fibers $cached
${compute}ok
"

# fiber-l059.c (law L059, spec 027 R2): seeded random scope trees left by every exit form; after each exit every child
# has ended and the live-child count is 0. Its per-form counts go to stderr.
check fiber-l059 "ok
"

# fiber-l062.c (law L062, spec 027 R4): seeded random spawn and finish sequences under `limit: n` for several n; the
# children alive never exceed n at a spawn entry, a spawn return or a child start. Its per-limit counts go to stderr.
check fiber-l062 "ok
"

# fiber-task.c (spec 027 T56): byn_task joins in either order, a default-policy failure cancels the joiner and fails the
# scope, a collected failure stays in its task, a join with a cancel pending returns at once.
check fiber-task "order B-done@10 A-done@30 join-A:0@30 join-B:0@30 exit:0@30
default-policy A-fails@10 join-B:canceled@10 B-canceled@10 exit:42@10
collect A-fails@10 B-done@50 join-B:0@50 join-A:42@50 exit:0@50
pending join-A:canceled@0 A-canceled@0 exit:0@0
ok
"

# fiber-deadline.c (spec 027 T70): `timeout:`/`until:` deadlines on the timer heap, zero and past deadlines, the
# earlier of two, a child failure before the deadline winning, no timer outliving its scope, nested deadlines,
# Fiber.checkCanceled, and a real 20 ms timeout around a 1 s sleep.
check fiber-deadline "timeout child-defer@50 exit:7@50
zero body-canceled@0 exit:7@0
past body-canceled@1000 exit:7@1000
both until-first child-defer@30 exit:7@30
both timeout-first child-defer@30 exit:7@30
failure-first child-fails@10 child-defer@10 exit:42@10 after@110
failure-unwinding child-fails-unwinding@20 exit:7@20
left normal child-done@10 exit:0@10 after@110
left early child-defer@10 exit:0@10 after@110
nested child-defer@30 inner-exit-canceled@30 exit:7@30
check child-fails@1 check-canceled@1 exit:42@1
real status 7, in bounds 1
ok
"

# fiber-shield.c (spec 027 T76): shields hold a cancel of an enclosing scope; a `defer` shield's grace arms only once a
# cancel is held, and when it runs out the next `defer` shield gets its own; explicit shields, nested limits, a zero
# limit, a scope opened inside a shield, each shield's own budget (owner Q4), and an inner shield expiring under an
# outer one that still holds the cancel.
check fiber-shield "pending owner-canceled@10 defer1-sleep:0@210 defer1-exit:canceled@210 scope-exit:42@210
mid-cancel defer-sleep:0@300 defer-exit:canceled@300 scope-exit:42@300
mid-late defer-sleep:0@5050 defer-exit:canceled@5050 scope-exit:42@5050
grace-expires owner-canceled@10 defer1-sleep:canceled@5010 defer1-exit:canceled@5010 defer2-sleep:0@6010 defer2-exit:canceled@6010 scope-exit:42@6010
no-cancel defer-sleep:0@10000 defer-exit:0@10000
explicit-cancel shield-sleep:0@200 shield-exit:canceled@200 scope-exit:42@200
explicit-timeout shield-sleep:canceled@1000 shield-exit:7@1000 scope-exit:0@1000
nested inner-sleep:canceled@100 inner-exit:canceled@100 outer-exit:7@100
zero shield-sleep:canceled@0 shield-exit:7@0
scope-inside inner-child:0@50 shield-exit:canceled@60 inner-child-again:canceled@60 inner-scope-exit:canceled@60 scope-exit:42@60
own-grace-unwind shield-sleep:canceled@2000 defer-sleep:0@5000 defer-exit:canceled@5000 shield-exit:canceled@5000 scope-exit:42@5000
own-grace-held shield-sleep:0@100 defer-sleep:0@3100 defer-exit:canceled@3100 shield-exit:canceled@3100 scope-exit:42@3100
nested-inner-expires outer-sleep:0@100 inner-sleep:canceled@1100 inner-exit:canceled@1100 outer-exit:canceled@1100 scope-exit:42@1100
ok
"

# fiber-cancel-cell.c (spec 027 T80): CancelSource cells: two sources, a cancel after the scope, outer and inner
# cancels in both orders, one source on two scopes (siblings, nested), a source against a deadline, a self-cancel.
check fiber-cancel-cell "two-sources cancel@10 one-unwinds@10 one-exit:0@10 two-done@100 two-exit:0@100
two-sources isCanceled 1 0
late first-exit:0@10 late-cancel-reads-canceled@10 second-body-canceled@20 second-exit:0@20
inner-then-outer grandchild-unwinds@10 inner-exit:canceled@10 outer-exit:0@10
outer-then-inner grandchild-unwinds@10 inner-exit:canceled@10 outer-exit:0@10
twice-siblings cancel@10 right-unwinds@10 left-unwinds@10 right-exit:0@10 left-exit:0@10
twice-nested cancel@10 inner-child-unwinds@10 inner-exit:canceled@10 outer-exit:0@10
cancel-before-deadline cancel@10 src-unwinds@10 src-exit:0@10
deadline-no-cancel src-unwinds@50 src-exit:7@50
cancel-during-unwind unwinding@50 cancel@50 src-exit:7@50
deadline-then-cancel src-unwinds@50 src-exit:7@50 cancel@60
canceled-child-fails cancel@10 child-fails@10 src-exit:0@10
self body-canceled@5 child-unwinds@5 self-exit:0@5
ok
"

# fiber-channel.c (spec 027 T85): channels: three shared senders into capacity 2, closed by the receiver's drop,
# parked send and receive canceled, close of one sender, parked senders in order, a handoff before a cancel, and
# try_send (callbacks rule 22).
check fiber-channel "three-senders received:15 max-buffered:2
closed receiver-drops parked-send:9 later-send:9 dropped-sum:3
cancel receive-canceled send-canceled exit:42 buffered:1 kept:5 rc-null
close-one close-first second-sends got:11@20 second-drops null@30
fifo park:1 park:2 park:3 recv:0 recv:1 recv:2 recv:3 sent:1 sent:2 sent:3
handoff-then-cancel race-recv:21 race-send:0
destructor-drops-last-sender destructor-dropped:1
try-send queued:1 full:1 count:1 recv:1 woke:1 recv:3 closed:9
ok
"

# io-hosted.c (spec §18.1 rules 23, 24): Io.Hosted's helper thread wakes a poll(2) host loop for a pipe and a timer;
# fibers run only inside byn_io_turn; an idle turn does not panic; the host drops once at the exit. POSIX only.
check io-hosted "ok
"

# fiber-io.c (spec 027 T93, T95): Io.Blocking's inline spawns and a deadline over an inline sleep, Io.Simulated's
# virtual clock, `provide io:` blocks of Io.Evented and Io.Blocking (one entered by the thread: on Windows it is
# converted to a fiber and back, so the thread is no fiber after it), a block's exit waiting for its fibers, an outer
# deadline firing inside a block, a cancel from a block's fiber arming an outer `defer` shield's grace on the outer
# scheduler, shield limits on two clocks, a `defer` shield's grace armed inside a block entered after it, an outer kill-wait reaped inside one (POSIX), the suspending stdin reads refused
# under Io.Simulated (POSIX), and the deadlock panic of both kinds (POSIX: fork; the Windows build prints the expected lines).
thread_fiber=
[ $windows = 1 ] && thread_fiber=" still-a-fiber:0"
check fiber-io "provide-thread c9-start c9-end p9 exit:0$thread_fiber
blocking c1-start c1-end p1 c2-start c2-end p2 c3-start c3-end p3 exit:0
blocking-deadline child-woke@30 parent@30 exit:77
simulated start@0 t20 @20 t30 @30 t20 @40 t30 @60 t20 @60 t30 @90 exit:0
provide block inner1 inner2 inner1-again inner2-again inner-exit:0 after-block outer-woke@5 outer-exit:0
provide-blocking c7-start c7-end p7 exit:0
spawn-into-outer block-end late-child-done after-block exit:0
outer-deadline canceled @30 exit:77
grace-cross graced-canceled@5001 graced-exit:canceled exit:42
clock-cap slept @500 inner-exit:0 outer-exit:0
defer-block block-slept@100 after-canceled@5010 defer-exit:canceled exit:77
outer-reap inner-slept after-block dropped-before-1s:1 total-under-1s:1
stdin read st:7 got:0 readLine st:7 got:0 | outside st:0 got:hello
deadlock-blocking panic: fiber \`first\` (main.byn:12) waits on \`receive\`, which no running fiber can complete aborted:1
deadlock-simulated panic: fiber \`first\` (main.byn:12) waits on \`receive\`, which no running fiber can complete aborted:1
deadlock-evented panic: fiber \`first\` (main.byn:12) waits on \`receive\`, which no running fiber can complete aborted:1
deadlock-many shown:4 more:26 total:30 under-1024:1 aborted:1
ok
"

# child-start.c (spec 027 T110): Io.start's refusals, default signals and an empty mask on the posix_spawn and fork
# paths, the parent's process group (T166), non-blocking close-on-exec parent ends, take once, the live list, the blocking wait.
if [ $windows = 1 ]; then skip child-start.c "POSIX only (Windows children: T123)"
else
    check child-start "refuse empty:1 nul-arg:5 nul-dir:6 bad-env:6 missing:1 no-dir:1 file-dir:4 out:null live:0
spawn ign: mask: group:shared fds:bbb | ours:NNN retake:null live:1->0 wait:0:0
fork ign: mask: group:shared fds:bbb | ours:NNN retake:null live:1->0 wait:0:0
group shared:yes wait:0:3 signaled:10:15 live:0
blocking wait:0:4 live:0
ok
"
fi

# child-io.c (spec 027 T111): line reads (cap, invalidUtf8), chunk reads, the combined read of two full pipes, stdin
# back-pressure and `closed` without SIGPIPE, the child's own SIGPIPE, wait and a taken stdin, `signaled`, the drop's
# kill of the child only (T166), its shielded bounded kill-wait and stderr line, a canceled wait, max below 1.
if [ $windows = 1 ]; then skip child-io.c "POSIX only (Windows child I/O: T123)"
else
    check child-io "lines max:10 [one] [two] [] [three] <null>
lines max:4 <long> <long> [ij] [xy] [abcd] <long> [e] <null>
lines max:8 <utf8> [ok] <null>
lines max:8 [abc] [de] <null>
chunks wait:0:0 [hel] [lo] <null>
combined stdout:150000 stderr:200001 several:yes wait:0:0
combined both-taken:0:null
write 1MiB:0 ticks-during:yes wait:0:0
write after close:99 sigpipe:default pending:no
child sigpipe:10:13
closer closes then wait:0:6
signaled:10:9
drop fast:yes child-gone:yes live:0
drop child-only:yes grandchild-runs:yes
expiry bounded:yes shielded:yes others-ran:yes stderr-names-pid:yes scope:0 live:0
orphan reaped:yes next-wait:0:7 loop-children:0
wait canceled:yes fast:yes gone:yes live:0
max-zero panics:yes
ok
"
fi

# child-abort.c (spec 027 T124): a panic in one fiber runs only its own handler, then Panic.handler; both abort sites
# (the chain's end, a panic in a handler) and out of memory kill every live child first, before a flush
# to a closed stdout can end the process by SIGPIPE.
if [ $windows = 1 ]; then skip child-abort.c "POSIX only (Windows children: T123)"
else
    check child-abort "panic aborted:yes children-gone:yes out:B-handler hook panic: boom|
handler-panic aborted:yes children-gone:yes out:B-handler panic: boom|panic in a panic handler: again|
oom aborted:yes children-gone:yes out:B-handler hook panic: out of memory|
closed-stdout sigpipe:yes children-gone:yes out:B-handler hook 
ok
"
fi

# child-reaped.c (spec 027 R10, rv-027-t110): a drop sends no signal to a child the event loop already reaped (its pid
# may be reused); a running child's drop sends one (to the child, T166). The driver stubs kill.
if [ $windows = 1 ]; then skip child-reaped.c "POSIX only"
else
    check child-reaped "reaped kills:0 live:0
running kills:1 live:0
ok
"
fi

# child-drop-notice.c (todo 2026-12-04 027 T110 review): the line a drop prints when its child outlives the kill-wait
# says what happens to it: nothing reaps it under Io.Blocking, only a later event-loop poll in a fiber. Stubs kill.
if [ $windows = 1 ]; then skip child-drop-notice.c "POSIX only"
else
    check child-drop-notice "blocking: child process N did not exit within 50 ms of its kill; it is not reaped
blocking unreaped:yes
fiber: child process N did not exit within 50 ms of its kill; it is reaped only if the event loop polls again
fiber registered:1
fiber registered after poll:0
ok
"
fi

# child-read-into.c (spec 027 T162): chunk reads into a caller buffer: Child's combined read with its stream, a
# ChildReader after a readLine, Io.stdin, 4 MiB streamed with no heap growth (glibc), an empty buffer traps.
if [ $windows = 1 ]; then skip child-read-into.c "POSIX only (Windows child I/O: T123)"
else
    want="combined out:abc out:de err:XY out:fg <null>
reader line:0:[one] [two-] [thre] [e/fo] [ur] <null>
"
    ldd --version 2>&1 | grep -qi glibc && want="${want}stream 4194304 bytes, heap grew 0
" || want="${want}stream 4194304 bytes, heap unmeasured
"
    check child-read-into "${want}stdin [he] [ll] [o] <null>
empty-buffer traps:yes
ok
"
fi

# stdin-read.c (spec 027 T104): suspending stdin reads: a line read parks on fd 0 through poll while a writer fiber
# runs, FIFO readers, a canceled waiter leaves the queue, stdout flushed first, the read-ahead drained by every later read,
# fd 0's flags kept. Windows: stdin-read-win.c.
if [ $windows = 1 ]; then skip stdin-read.c "POSIX only (Windows: stdin-read-win.c)"
else
    check stdin-read "sched L-read C-read D-read W-stdout:[prompt] W-wrote Q-read L:[one] L-again Q:canceled C:0:[two/] K-done D:0:[thre] L:[e] L-again L:[four] L-again L:null
blocking b1:[a] b2:err99 some:0:[e] all:0:[fgh/rest]
nonblock nb-block:[delayed] nb-sched:[async] nb-eagain:[retry]
flags kept 1 nb-kept 1
ok
"
fi

# stdin-read-win.c (spec 027 T105): the Windows stdin reader thread: a line read parks while the thread reads and a
# writer fiber runs, FIFO readers, a canceled waiter leaves the queue, a read canceled in flight consumes no stdin,
# blocking reads right after a cancel go through the thread in order, the end for every later reader, exit while the
# thread is alive, and a child inheriting stdin through Io.run while a fiber is parked on stdin.
if [ $windows = 0 ]; then skip stdin-read-win.c "Windows only"
else
    check stdin-read-win "sched L:[one] L:[e] L:[four] C:0:[two/] D:0:[thre] Q:canceled order C D prompt:[prompt] parked:1
cancel X:canceled unconsumed:5 Y:[late]
blocking b1:[blk] some:0:[r] all:0:[esttail]
end E1:null E2:null E3:0:[]
exit exited
f:child exited F:[after]
ok
"
fi

# child-signal.c (spec 027 R10, T166, T167): children share the parent's group; a SIGTERM or SIGINT sent to the parent
# is forwarded to the child, a Ctrl-C typed on a pty reaches it through the group; a child still running after the
# bounded wait is listed on stderr with the commands that stop it; the sent-or-terminal rule.
if [ $windows = 1 ]; then skip child-signal.c "POSIX only"
else
    check child-signal "term died:yes child-gone:yes notice:none
int died:yes child-gone:yes notice:none
self-int died:yes child-gone:yes notice:none
tty-int died:yes child-gone:yes notice:none
ignored-int died:yes child-gone:yes notice:child process <child> (/bin/sh) is still running after SIGINT|stop it: kill <child>|force it: kill -9 <child>|
ignored-tty-int died:yes child-gone:yes notice:child process <child> (/bin/sh) is still running after SIGINT|stop it: kill <child>|force it: kill -9 <child>|with what they started: kill -- -<group>|
forward int-sent:1 int-tty:0 quit-tty:0 hup-tty:0 hup-queued:1 term-tty:1
ok
"
fi

# child-signal-mask.c: fatal signals blocked around waitpid (wait/drop/reap), in handler sa_mask, and around link/unlink.
if [ $windows = 1 ]; then skip child-signal-mask.c "POSIX only"
else
    check child-signal-mask "wait:1 drop:1 reap:1 sa_mask:1 link:1 unlink:1 wake:1 wait-reaped:1 drop-reaped:1
ok
"
fi

# child-signal-twice.c: a second fatal signal during the notice wait does not re-enter the handler; the first wins.
if [ $windows = 1 ]; then skip child-signal-twice.c "POSIX only"
else
    check child-signal-twice "notices:1 died:SIGTERM
ok
"
fi

# signals-receiver.c (§13.11, runtime 34): pending bits, coalescing, a refused second claim, the restored disposition.
if [ $windows = 1 ]; then skip signals-receiver.c "POSIX only"
else
    check signals-receiver "open 1 0
resize 0 then -1
terminate 4
second 0 1
restored 1
"
fi

# assert-diff.c: byn_assert_diff (spec 029 T15a–T15c), under AddressSanitizer (leaks included on Linux) where the compiler links it;
# elsewhere plainly, with a skip line for the sanitizer. Then the R17 bound without ASan: the 1 MiB pair grows the peak RSS
# by under 64 MiB (POSIX; Windows prints 0) and takes under 2 s; the width test of R11 on two 32 MiB sides keeps the same
# bound; a struct's debug lines keep their `\\` as written (`fields`).
printf 'int main(void) { return 0; }\n' >"$work/asan-probe.c"
if "${cc[@]}" -fsanitize=address "$work/asan-probe.c" -o "$work/asan-probe.exe" >/dev/null 2>&1; then
    if "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -fsanitize=address -I "$rt" \
            "$here/assert-diff.c" "$rt/bayan-rt.c" -o "$work/assert-diff-asan.exe" $lib >"$work/assert-diff-asan.build" 2>&1; then
        # LeakSanitizer runs on Linux only: elsewhere (macOS clang) `detect_leaks=1` is a fatal ASan error, so ASan runs there
        # without the leak check.
        leaks=0; [ "$(uname -s)" = Linux ] && leaks=1
        out=$(ASAN_OPTIONS=detect_leaks=$leaks asanrun "$work/assert-diff-asan.exe" 2>&1 | tr -d '\r')
        [ "$out" = ok ] && ok "assert-diff.c (asan)" || bad "assert-diff.c (asan)" "$out"
    else bad "assert-diff.c (asan)" "build failed: $(cat "$work/assert-diff-asan.build")"; adfail=1; fi
else
    skip "assert-diff.c (asan)" "no AddressSanitizer"
    check assert-diff "ok
"
    [ -e "$work/assert-diff.exe" ] || adfail=1  # check already reported the build failure
fi
if [ "${adfail:-0}" = 1 ]; then :  # the build failure is already reported above
elif build assert-diff; then
    read -r _ kib _ ms <<<"$("$work/assert-diff.exe" rss | tr -d '\r')"
    if [ -n "$kib" ] && [ "$kib" -lt 65536 ] && [ "$ms" -lt 2000 ]; then ok "assert-diff.c rss"
    else bad "assert-diff.c rss" "rss ${kib:-?} KiB, ${ms:-?} ms"; fi
    # R11's width test on two 32 MiB one-line sides stays under the same 64 MiB bound (Windows prints 0).
    read -r _ kib <<<"$("$work/assert-diff.exe" wide | tr -d '\r')"
    if [ -n "$kib" ] && [ "$kib" -lt 65536 ]; then ok "assert-diff.c wide"
    else bad "assert-diff.c wide" "rss ${kib:-?} KiB"; fi
    out=$("$work/assert-diff.exe" fields 2>&1 | tr -d '\r')
    [ "$out" = ok ] && ok "assert-diff.c fields" || bad "assert-diff.c fields" "$out"
else bad assert-diff.c "build failed: $(cat "$work/assert-diff.build")"; fi
# owned-box.c (callbacks task 2): an Owned box released with the allocator that made it, whatever byn_context is.
check owned-box "fixed requests 1
ok
"

# text-owned.c (spec 033): a Text's copy, borrow and release, each release through the allocator that made it.
check text-owned "copy ok
borrow ok
release ok
second release ok
empty ok
arena ok
other context ok
second owner ok
use of moved ok
own record gone ok
ok
"

# strbuf-to-text.c (Q1380): StrBuf.toText zero-copy transfer, reuse, viewed/borrowed/cross-arena copy, and debug handoff.
check strbuf-to-text "unviewed transfer ok
reuse ok
empty sized ok
viewed copy ok
cross arena copy ok
borrowed copy ok
debug handoff ok
ok
"

# callbacks-registry.c (callbacks task 6, §18.1 rules 6, 9, 10, 13, 14): every state transition, generation advance, stale
# release a no-op, draining and tombstone; then the three panics of rule 13, each on stderr with nothing on stdout.
# callbacks-key-32.c is built with BYN_CB_NARROW_KEYS (the 16 + 16 layout, §18.1 rule 12): retirement at the maximum
# generation, and `callback registry full` past the capacity. callbacks-close-at-exit.c (rule 20): the leak report on
# stderr, no handler run at exit. The panic cases exit non-zero with `panic: <message>` as the first stderr line.
check callbacks-registry "reserve live idx 0 gen 1 key 1 bits 32
call 1
begin-close 1 closing
closing-call 1
release free drops 1 gen 2
stale-release free drops 1 gen 2 begin-close 0
reuse idx 0 gen 2 key 2
draining draining depth 1 drops 1
handler during drain 2
reserve-while-draining idx 1 live key 4294967297
exit free drops 2
tombstone begin 1 made 1 tombstone drops 3
once-call -1 free
tombstone-release free drops 4 begin-close 0
tombstone-in-call 1 draining depth 1
tombstone-in-call-exit free drops 5
nested depth 2 drops 5
nested-released draining depth 2 drops 5
nested-inner-exit draining depth 1 drops 5 alive 8
nested-outer-exit free depth 0 drops 6
ok
"
cb_panic() { # <exe> <mode> <message>: a panic exits non-zero, prints nothing on stdout, and names the panic first on stderr
    ("$work/$1.exe" "$2" >"$work/$1-$2.out" 2>"$work/$1-$2.err") 2>/dev/null; local rc=$?
    # a close on abort prints the leak report before the panic line (rule 20), so the panic line may follow other lines
    if [ $rc -ne 0 ] && [ ! -s "$work/$1-$2.out" ] && tr -d '\r' <"$work/$1-$2.err" | grep -qxF "panic: $3"; then ok "$1 $2 panics"
    else bad "$1 $2" "exit $rc, stdout $(head -c 80 "$work/$1-$2.out"), stderr: $(head -n 3 "$work/$1-$2.err" | tr -d '\r' | tr '\n' '|')"; fi
}
if build callbacks-registry; then
    cb_panic callbacks-registry stale "callback on a released registration"
    cb_panic callbacks-registry closed-stale "callback on a released registration"
    cb_panic callbacks-registry reentered "callback re-entered"
    if [ $windows = 1 ]; then skip "callbacks-registry foreign" "POSIX threads"
    else
        if "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -I "$rt" -pthread "$here/callbacks-registry.c" \
                "$rt/bayan-rt.c" -o "$work/callbacks-registry.exe" $lib >"$work/callbacks-registry.build" 2>&1; then
            cb_panic callbacks-registry foreign "callback on a foreign thread"
            cb_panic callbacks-registry closed-foreign "callback on a foreign thread"
        else bad "callbacks-registry foreign" "build failed: $(cat "$work/callbacks-registry.build")"; fi
    fi
else bad callbacks-registry.c "build failed: $(cat "$work/callbacks-registry.build")"; fi
# callbacks-panic-close.c (rule 20): a panic closes the registry before its hook runs, so the hook's call gets the else value
# (0) and the handler does not run; the debug leak report comes on stderr before the panic line.
if build callbacks-panic-close; then
    ("$work/callbacks-panic-close.exe" >"$work/cpc.out" 2>"$work/cpc.err") 2>/dev/null; rc=$?
    tr -d '\r' <"$work/cpc.out" >"$work/cpc.lf"; tr -d '\r' <"$work/cpc.err" >"$work/cpc.ef"
    if [ $rc -ne 0 ] && [ "$(cat "$work/cpc.lf")" = "hook-enter 0" ] &&
        [ "$(cat "$work/cpc.ef")" = "$(printf 'callback leak: reserved at main.byn:5\npanic: boom\n  at main.byn:9')" ]; then ok callbacks-panic-close.c
    else bad callbacks-panic-close.c "exit $rc: $(cat "$work/cpc.lf") / $(cat "$work/cpc.ef")"; fi
else bad callbacks-panic-close.c "build failed: $(cat "$work/callbacks-panic-close.build")"; fi
if "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -DBYN_CB_NARROW_KEYS -I "$rt" "$here/callbacks-key-32.c" \
        "$rt/bayan-rt.c" -o "$work/callbacks-key-32.exe" $lib >"$work/callbacks-key-32.build" 2>&1; then
    check_key32=$("$work/callbacks-key-32.exe" 2>&1 | tr -d '\r'); want_key32='key 1 index 0 gen 1 bits 16 fits32 1
before-max index 0 gen 65534 drops 65533
retired 1 drops 65534
next index 1 gen 1
ok'
    [ "$check_key32" = "$want_key32" ] && ok callbacks-key-32.c || bad callbacks-key-32.c "unexpected: $check_key32"
    cb_panic callbacks-key-32 full "callback registry full"
else bad callbacks-key-32.c "build failed: $(cat "$work/callbacks-key-32.build")"; fi
# The close-at-exit report: stdout is the trace, stderr the leak lines of a debug build, one per live or closing slot
# and tombstone in slot order.
if "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -I "$rt" "$here/callbacks-close-at-exit.c" \
        "$rt/bayan-rt.c" -o "$work/callbacks-close-at-exit.exe" $lib >"$work/callbacks-close-at-exit.build" 2>&1; then
    "$work/callbacks-close-at-exit.exe" >"$work/cae.out" 2>"$work/cae.err"; rc=$?
    tr -d '\r' <"$work/cae.out" >"$work/cae.lf"; tr -d '\r' <"$work/cae.err" >"$work/cae.ef"
    printf 'before-close drops 2\nafter-close drops 2 enter 0\nok\n' >"$work/cae.want"
    printf 'callback leak: reserved at main.byn:12\ncallback leak: reserved at main.byn:14\ncallback tombstone: reserved at main.byn:16\n' >"$work/cae.ewant"
    if [ $rc -eq 0 ] && cmp -s "$work/cae.lf" "$work/cae.want" && cmp -s "$work/cae.ef" "$work/cae.ewant"; then ok callbacks-close-at-exit.c
    else bad callbacks-close-at-exit.c "exit $rc: $(cat "$work/cae.lf") / $(cat "$work/cae.ef")"; fi
else bad callbacks-close-at-exit.c "build failed: $(cat "$work/callbacks-close-at-exit.build")"; fi
# callbacks-grow.c (§18.1 rule 12): the slot table grows past its first 4096 slots in chunks that never move, so a key
# reserved before the growth still dispatches, and every released slot is reused.
check callbacks-grow "first idx 0 gen 1
reserved 10000 last idx 9999 drops 0
early-call 1 late-call 1
released drops 10000
reuse idx 0 gen 2
ok
"
# worker-inbox.c (spec 027 T208, T293): fibers placed on worker 1 get ids and their home; two wakes for one parked fiber
# wake it once; a wake for an ended fiber, or an unknown id, is dropped; the started thread is joined at the stop.
if [ $windows = 1 ]; then skip worker-inbox.c "POSIX only (worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check worker-inbox "wake home:1 woken:1 status:0 delivered:1 dropped:1
ended dropped:1 unknown dropped:1 drops:2 delivered:0 woken:1
self-cancel canceled:1 done:1
stop threads:0
ok
"
fi

# worker-stop.c (spec 027 T267): byn_worker_stop joins every started I/O and compute worker of the innermost set, each
# freeing its stack cache as it ends (its inbox: the sanitizer runs' leak check); a nested set started by a fiber of
# worker 0 is joined while the outer set's worker 1 still runs, before the outer; the abort path does not join (fork).
if [ $windows = 1 ]; then skip worker-stop.c "POSIX only (worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check worker-stop "all threads:3->0 io2-started:0 set-io1:cache-${cache_state}->0 set-c0:cache-${cache_state}->0 set-c1:cache-${cache_state}->0
nested threads:0 inner-io1:cache-${cache_state}->0 inner-c0:cache-${cache_state}->0 outer-io1-running outer-io1:cache-${cache_state}->0
abort signaled:1 under-2s:1
ok
"
fi

# worker-placement.c (spec 027 T209, P2): least-loaded by resident count (parked fibers count, ended ones stop counting),
# ties to the lowest index; the compute pool is placed on separately; no worker starts before a fiber is placed on it.
if [ $windows = 1 ]; then skip worker-placement.c "POSIX only (worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check worker-placement "io none-started 1 2 3 0 1 2 3 0
io after worker 2 emptied 2 2 1
compute 0 1 2 0 1 2
resident io 3 3 2 2 compute 2 2 2
ok
"
fi

# cancel-cell-threads.c (spec 027 T211, P4): one source canceled from worker 0 unwinds scopes on workers 1 and 2 with
# one message per worker; the same from a thread that is no worker; a child canceled by id, an ended id skipped; 300
# attaches racing a cancel, each attached after the cancel canceled at once (cells freed: the sanitizer runs).
if [ $windows = 1 ]; then skip cancel-cell-threads.c "POSIX only (worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check cancel-cell-threads "from-worker exits 0 0 0 fast:1 is-canceled:1 messages io1:1 io2:1
from-thread exits 0 0 fast:1
child sleeper:canceled fast:1 ended-skipped:1 scope-exit:0
race rounds:300 consistent:1
ok
"
fi

# channel-threads.c (spec 027 T212, P5): three senders on workers 1-3 into one receiver on worker 0 (every item once, in
# each sender's order); a receiver on worker 1; the receiver's drop closing senders parked on workers 1 and 2; a parked
# remote receiver canceled by id; 200 rounds of a settle racing a cancel, each outcome consistent with the buffer.
if [ $windows = 1 ]; then skip channel-threads.c "POSIX only (worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check channel-threads "fan-in items:3000 each-once:1 per-sender-order:1
to-worker items:1000 order:1
closed senders:99 99 dropped-items:1
cancel receive:canceled send-after:0 buffered:1
race rounds:200 consistent:1
ok
"
fi

# lock-threads.c (spec 027 T245, T273, P12, P14): fibers on four workers add under one Mutex (exact total, never two
# inside); a second lock() by a Mutex's holding thread and an AsyncMutex's holding fiber panics naming the declaration
# and the first lock (forked); AsyncMutex waiters on workers 1-3 take it in FIFO order, each on its own worker; a parked
# waiter canceled by id leaves the queue; 200 rounds of a hand-off racing a cancel end consistent and free; (T292) 200
# rounds of four Arc handles dropped at once on workers 0-3 run the payload's drop once a round, after every read; (T276)
# 64-, 32- (compare-exchange loop), 16- and 8-bit atomic adds from workers 0-3 are exact.
if [ $windows = 1 ]; then skip lock-threads.c "POSIX only (fork; worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check lock-threads "relock mutex panics:1 names-both:1
relock async panics:1 names-both:1
mutex total:8000 exact:1 overlap:0
async fifo queued:3 order:123 on-home:3 free:1
async cancel lock:canceled queue-after:0 free:1
async race rounds:200 consistent:1
arc drop race rounds:200 counted:1 drops:200 reads:800 early:0
atomic add64:8000 cas32:8000 add16:8000 add8:64 exchange-old:8000 cas-miss-kept:1
ok
"
fi

# fiber-stays-on-worker.c (spec 027 T210, R15, L065's proof case): fibers on workers 1-3 woken from another worker by
# a channel item, a cancel by id, their child's exit and an AsyncMutex hand-off each resume on the worker they were
# placed on, 20 rounds each; a runtime that pushed a remote fiber onto the waker's queue fails it.
if [ $windows = 1 ]; then skip fiber-stays-on-worker.c "POSIX only (worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check fiber-stays-on-worker "channel woken:20 on-home:20
cancel woken:20 on-home:20
child woken:20 on-home:20
lock woken:20 on-home:20
ok
"
fi

# child-table-signal.c (spec 027 T213, P7): children started on three workers are all in the process's slot table; a
# panic on worker 0 kills them all; a sent SIGTERM is forwarded to them all; the notice names a child of worker 2 and
# its program; SIGCHLD wakes every worker and each reaps its own child (pipes held open by a grandchild). child-signal.c
# above still passes.
if [ $windows = 1 ]; then skip child-table-signal.c "POSIX only"
else
    check child-table-signal "abort slots:3 died:yes children-gone:yes notice:none
term slots:3 died:yes children-gone:yes notice:none
notice slots:3 died:yes children-gone:yes notice:child process <child> (/bin/sh) is still running after SIGTERM|stop it: kill <child>|force it: kill -9 <child>|
reap codes 3 4 5 under-1s:1 slots-left:0
ok
"
fi

# stdin-waiters-threads.c (spec 027 T214, P7): stdin readers queued on workers 0, 1, 2 and 0 get the lines in the order
# they queued, each woken on its own worker; a waiter on worker 1 canceled by id leaves the queue; eight printers on
# four workers write 1600 lines through a pipe on fd 1 and none is split.
if [ $windows = 1 ]; then skip stdin-waiters-threads.c "POSIX only (worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check stdin-waiters-threads "fifo R0:[one] R1:[two] R2:[three] R0b:[four]
cancel O:[five] W1:canceled W2:[six] W0:[seven]
lines 1600 whole:1
ok
"
fi

# own-table-threads.c: the ownership table of a debug build has a lock.
if [ $windows = 1 ]; then skip own-table-threads.c "POSIX only (the driver uses pthreads)"
else check own-table-threads "ok
"; fi

# symbol-intern-threads.c (spec 027 T215, P8): eight threads intern 5000 overlapping texts in their own orders while
# reading texts back as the table grows: one id per text on every thread, distinct ids, each text reads back, literals
# from byn_sym_init keep their ids. Plain threads, so the ThreadSanitizer run (T260) sees every access.
if [ $windows = 1 ]; then skip symbol-intern-threads.c "POSIX only (the driver uses pthreads)"
else
    check symbol-intern-threads "threads:8 texts:5000 equal:1 distinct:1 text-ok:1 reads-ok:1 literals-kept:1
ok
"
fi

# panic-workers.c (spec 027 T216, P7, R12c): 30 rounds of two workers panicking at once, each with a handler and a
# streamed child: one handler, one Panic.onPanic and one trace per round, SIGABRT, both children gone; the `aborting`
# flag is clear before any panic. (`run/panic-two-workers` is T223's.)
if [ $windows = 1 ]; then skip panic-workers.c "POSIX only (fork; worker threads beyond worker 0 are not on Windows yet, spec 027 P2W1-4)"
else
    check panic-workers "two-panics rounds:30 one-handler:1 one-hook:1 one-trace:1 aborted:1 children-gone:1 flag-before:0
ok
"
fi

# alloc-stats.c: plan 025 pass 2 counters. With -DBYN_ALLOC_STATS the exit line goes to $BYN_ALLOC_STATS_OUT (appended),
# else to stderr; without the define nothing is written. The peak is in usable block bytes (allocator-dependent), so it
# is checked as a range: one 1 MiB block live at a time gives at least 1 MiB and under 1 MiB + 64 KiB.
stats='6	2097622	peak-ok	3	96'
peak() { awk -F'\t' -v OFS='\t' 'NF == 5 { $3 = ($3 >= 1048576 && $3 < 1114112) ? "peak-ok" : "peak=" $3 } 1'; }
if build alloc-stats && mv "$work/alloc-stats.exe" "$work/alloc-stats-off.exe" &&
    "${cc[@]}" -std=c11 -fwrapv -ffp-contract=off -w -O0 -g -DBYN_DEBUG -DBYN_ALLOC_STATS -I "$rt" "$here/alloc-stats.c" \
        "$rt/bayan-rt.c" -o "$work/alloc-stats.exe" $lib >"$work/alloc-stats.build" 2>&1; then
    printf 'earlier\n' >"$work/alloc-stats.tsv"
    BYN_ALLOC_STATS_OUT="$work/alloc-stats.tsv" "$work/alloc-stats.exe" 2>"$work/as-file.err"; rc1=$?
    (unset BYN_ALLOC_STATS_OUT; "$work/alloc-stats.exe" 2>"$work/as-stderr.err"); rc2=$?
    (unset BYN_ALLOC_STATS_OUT; "$work/alloc-stats-off.exe" 2>"$work/as-off.err"); rc3=$?
    got="$rc1 $rc2 $rc3|$(tr -d '\r' <"$work/alloc-stats.tsv" | peak)|$(tr -d '\r' <"$work/as-file.err")|$(tr -d '\r' <"$work/as-stderr.err" | peak)|$(cat "$work/as-off.err")"
    want="0 0 0|earlier
$stats||$stats|"
    [ "$got" = "$want" ] && ok alloc-stats.c || bad alloc-stats.c "unexpected: $got"
else bad alloc-stats.c "build failed: $(cat "$work/alloc-stats.build")"; fi

# run-terminate-fails.c: Windows only, against a runtime whose TerminateJobObject call always fails.
if [ $windows = 0 ]; then skip run-terminate-fails.c "Windows only"
else
    terminate='if (!TerminateJobObject(job, 1) ||'
    if [ "$(grep -cF "$terminate" "$rt/bayan-rt.c")" != 1 ]; then bad run-terminate-fails.c "no single TerminateJobObject call to replace"
    else
        mkdir "$work/rtf"
        cp "$rt/bayan-rt.h" "$work/rtf/"
        awk -v t="$terminate" '{ i = index($0, t); if (i) $0 = substr($0, 1, i - 1) "if (true ||" substr($0, i + length(t)); print }' "$rt/bayan-rt.c" >"$work/rtf/bayan-rt.c"
        if build run-terminate-fails "$work/rtf/bayan-rt.c"; then
            "$work/run-terminate-fails.exe" >"$work/rtf.out" 2>/dev/null
            rc=$?
            tr -d '\r' <"$work/rtf.out" >"$work/rtf.lf"
            printf 'result 5 in time 1\n' >"$work/rtf.want"
            if [ $rc -eq 0 ] && cmp -s "$work/rtf.lf" "$work/rtf.want"; then ok run-terminate-fails.c
            else bad run-terminate-fails.c "exit $rc: $(cat "$work/rtf.lf")"; fi
        else bad run-terminate-fails.c "build failed: $(cat "$work/run-terminate-fails.build")"; fi
    fi
fi

# blocking-deadlock-catch.c (W2-RT-H1): Io.Blocking deadlock panics caught by Test.assertPanics (byn_panic_catch /
# longjmp) must not leave dangling stack waiter nodes on channels, AsyncMutex, or stdin.
check blocking-deadlock-catch "channel-blocking-catch ok
mutex-blocking-catch ok
stdin-blocking-catch ok
ok
"

echo "$pass ok, $fail failed, $skipped skipped"
[ $fail -eq 0 ]

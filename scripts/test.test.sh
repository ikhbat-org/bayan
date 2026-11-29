#!/usr/bin/env bash
# Tests scripts/test.sh with each part replaced by a stub (TEST_SH_*): all passing exits 0 with one pass line per part;
# one failing exits 1 naming it, after the parts behind it ran; --jobs reaches the golden part; --only runs one part;
# --skip golden runs the others; --shard i/n reaches only the golden part as BAYAN_TEST_SHARD; a bad --jobs, --only, --skip
# or --shard exits 2; the default zig cache's o/ is trimmed once over 2000 entries to 1500 plus recent entries, a caller-set one is not.
# units.tsv (spec 020 T3): a failing run keeps its log directory, so each units.tsv case fails one part to read its rows back: one row
# per part in part order, tab-separated part/outcome/tests/seconds, the tests counted from the part's own output, a skip row for a
# part --skip leaves out or --only excludes. The parts skip() itself routes out (parity and scripts on Windows, reached by a fake
# uname) get that row too, under --only and under --skip.
# No driver is built: every part is stubbed.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
s="$root/scripts/test.sh"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/test-sh-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

# stub <name> <exit>: records its arguments in $tmp/<name>.args and exits <exit>.
stub() { printf '#!/bin/sh\necho "$@" > "%s/%s.args"\nexit %s\n' "$tmp" "$1" "$2" > "$tmp/$1"; chmod +x "$tmp/$1"; }
for p in golden bayan parity scripts runtime; do stub "$p" 0; done
export TEST_SH_GOLDEN="$tmp/golden" TEST_SH_BAYAN="$tmp/bayan" TEST_SH_PARITY="$tmp/parity" TEST_SH_SCRIPTS="$tmp/scripts" TEST_SH_RUNTIME="$tmp/runtime"
unset BAYAN_EXE

rc=0; out="$("$BASH" "$s" --jobs 3 2>&1)" || rc=$?
[ $rc = 0 ] || fail "all parts passing exited $rc: $out"
for p in golden bayan parity scripts runtime; do
  [ "$(grep -c "^test: $p  *pass " <<<"$out")" = 1 ] || fail "no one pass line for $p: $out"
done
[ "$(cat "$tmp/golden.args")" = "--jobs 3" ] || fail "--jobs 3 did not reach the golden part: $(cat "$tmp/golden.args")"

rm -f "$tmp"/*.args; stub bayan 1
rc=0; out="$("$BASH" "$s" --jobs 2 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/bayan\.log).*#\1#p' <<<"$out")"; case "$logs" in "$root"/tmp/test.*) rm -rf "$logs" ;; esac
[ $rc = 1 ] || fail "a failing part exited $rc, not 1: $out"
grep -q '^test: bayan  *FAIL ' <<<"$out" || fail "the failing part has no FAIL line: $out"
grep -qx 'test: FAILED bayan' <<<"$out" || fail "the failing part is not named at the end: $out"
[ -f "$tmp/parity.args" ] && [ -f "$tmp/scripts.args" ] && [ -f "$tmp/runtime.args" ] || fail "the parts after a failing one did not run: $out"

rm -f "$tmp"/*.args; stub bayan 0
printf '#!/bin/sh\necho "failed run/early-case"\necho "  ✗ a test block"\nseq 1 30\nexit 3\n' > "$tmp/golden"; chmod +x "$tmp/golden"
rc=0; out="$("$BASH" "$s" --only golden 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"; case "$logs" in "$root"/tmp/test.*) rm -rf "$logs" ;; esac
grep -qx '    failed run/early-case' <<<"$out" || fail "a failed case above the log's last 20 lines is not printed: $out"
grep -qx '      ✗ a test block' <<<"$out" || fail "a failed test block above the log's last 20 lines is not printed: $out"
stub golden 0

rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --only runtime --jobs 5 2>&1)" || rc=$?
[ $rc = 0 ] || fail "--only runtime exited $rc: $out"
[ -f "$tmp/runtime.args" ] && [ ! -f "$tmp/golden.args" ] && [ ! -f "$tmp/bayan.args" ] && [ ! -f "$tmp/parity.args" ] && [ ! -f "$tmp/scripts.args" ] \
  || fail "--only runtime ran another part: $out"

# --skip golden runs the other four parts; --shard i/n reaches the golden part as BAYAN_TEST_SHARD and no other part, a caller's
# value included (the bayan part's test blocks start the runner).
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --skip golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ ! -f "$tmp/golden.args" ] && ! grep -q '^test: golden ' <<<"$out" || fail "--skip golden ran the golden part (exit $rc): $out"
for p in bayan parity scripts runtime; do
  [ -f "$tmp/$p.args" ] || fail "--skip golden did not run $p: $out"
done
for p in golden bayan parity scripts runtime; do
  printf '#!/bin/sh\necho "${BAYAN_TEST_SHARD-unset}" > "%s/%s.shard"\n' "$tmp" "$p" > "$tmp/$p"; chmod +x "$tmp/$p"
done
rc=0; out="$(BAYAN_TEST_SHARD=9/9 "$BASH" "$s" --shard 2/5 2>&1)" || rc=$?
[ $rc = 0 ] || fail "--shard 2/5 exited $rc: $out"
[ "$(cat "$tmp/golden.shard")" = 2/5 ] || fail "the golden part saw BAYAN_TEST_SHARD=$(cat "$tmp/golden.shard"), not 2/5"
for p in bayan parity scripts runtime; do
  [ "$(cat "$tmp/$p.shard")" = unset ] || fail "the $p part saw BAYAN_TEST_SHARD=$(cat "$tmp/$p.shard")"
done
grep -q '^test: golden  *pass .*shard 2/5' <<<"$out" || fail "the golden summary line does not name the shard: $out"
for v in 0/4 5/4 a/b 3 /4 4/ 1/65 1/3/3 ""; do
  rc=0; out="$("$BASH" "$s" --shard "$v" --only golden 2>&1)" || rc=$?
  if [ -z "$v" ]; then
    [ $rc = 0 ] || fail "an empty --shard exited $rc: $out"
  else
    [ $rc = 2 ] && grep -q "^test.sh: --shard expects i/n" <<<"$out" || fail "--shard '$v' exited $rc: $out"
  fi
done
rc=0; "$BASH" "$s" --skip nope >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "--skip nope exited $rc, not 2"
for p in golden bayan parity scripts runtime; do stub "$p" 0; done


printf '#!/bin/sh\necho "$ZIG_GLOBAL_CACHE_DIR" > "%s/zig.dir"\n' "$tmp" > "$tmp/runtime"; chmod +x "$tmp/runtime"
rc=0; (unset ZIG_GLOBAL_CACHE_DIR; "$BASH" "$s" --only runtime >/dev/null 2>&1) || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/zig.dir")" = "$root/tmp/zig-global" ] || fail "an unset ZIG_GLOBAL_CACHE_DIR is not tmp/zig-global: $(cat "$tmp/zig.dir")"
rc=0; ZIG_GLOBAL_CACHE_DIR="$tmp/own-zig" "$BASH" "$s" --only runtime >/dev/null 2>&1 || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/zig.dir")" = "$tmp/own-zig" ] || fail "a set ZIG_GLOBAL_CACHE_DIR was replaced: $(cat "$tmp/zig.dir")"
stub runtime 0

# the default zig cache's o/ is trimmed once over 2000 entries to the newest 1500 plus any written in the last 10 minutes; a copy of
# test.sh under $tmp/fake makes $tmp/fake/tmp/zig-global the default, so the checkout's own cache is not touched. Entries hold
# a main.o; rt, the oldest, holds zig's libcompiler_rt.a and is kept (laws-nightly 44901747519).
mkdir -p "$tmp/fake/scripts/ci" "$tmp/fake/tmp/zig-global/o" "$tmp/own-zig/o"; cp "$s" "$tmp/fake/scripts/test.sh"; cp "$root/scripts/ci/env.sh" "$tmp/fake/scripts/ci/"
(cd "$tmp/fake/tmp/zig-global/o" && seq 1 2001 | xargs mkdir && seq 1 2001 | sed 's#$#/main.o#' | xargs touch \
  && mkdir rt && touch rt/libcompiler_rt.a && touch -t 202001010000 * && touch -t 201901010000 rt && mkdir new)
(cd "$tmp/own-zig/o" && seq 1 2001 | xargs mkdir && touch -t 202001010000 *)
# h/ manifests name inputs, not o/ entries: one naming main.c must go with the trim (else a hit fails FileNotFound), one
# naming only zig's own sources stays.
mkdir -p "$tmp/fake/tmp/zig-global/h"
printf '0 1 2 abc /w/tmp/x/main.c\n' > "$tmp/fake/tmp/zig-global/h/prog.txt"
printf '0 1 2 abc /zig/lib/compiler_rt.zig\n' > "$tmp/fake/tmp/zig-global/h/rt.txt"
# zig 0.17 writes a path NUL-terminated among bytes that are not UTF-8 (a UTF-8 locale stops BSD tr at them); zig's own
# gccmain.c and a prefix like main.c.o are not main.c.
printf '\273\224\001\000/w/tmp/y/bayan-rt.c\000\273\224' > "$tmp/fake/tmp/zig-global/h/bin"
printf '\001\000/zig/lib/libc/mingw/crt/gccmain.c\000\000' > "$tmp/fake/tmp/zig-global/h/gcc"
printf '\001\000/w/tmp/y/main.c.o\000' > "$tmp/fake/tmp/zig-global/h/ext"
rc=0; (unset ZIG_GLOBAL_CACHE_DIR; LC_ALL=en_US.UTF-8 "$BASH" "$tmp/fake/scripts/test.sh" --only runtime >/dev/null 2>&1) || rc=$?
[ ! -e "$tmp/fake/tmp/zig-global/h/prog.txt" ] || fail "a zig manifest naming main.c outlived the o/ trim"
[ ! -e "$tmp/fake/tmp/zig-global/h/bin" ] || fail "a NUL-terminated zig manifest naming bayan-rt.c outlived the o/ trim"
[ -f "$tmp/fake/tmp/zig-global/h/rt.txt" ] || fail "a zig manifest naming only zig's sources was removed"
[ -f "$tmp/fake/tmp/zig-global/h/gcc" ] || fail "a zig manifest naming zig's gccmain.c was removed"
[ -f "$tmp/fake/tmp/zig-global/h/ext" ] || fail "a zig manifest naming main.c.o was removed"
[ $rc = 0 ] || fail "test.sh with an old zig cache exited $rc"
[ "$(ls -A "$tmp/fake/tmp/zig-global/o" | wc -l | tr -d ' ')" = 1502 ] || fail "the default zig cache's o/ has $(ls -A "$tmp/fake/tmp/zig-global/o" | wc -l) entries, not 1502"
[ -d "$tmp/fake/tmp/zig-global/o/new" ] || fail "an o/ entry written in the last 10 minutes was trimmed"
[ -f "$tmp/fake/tmp/zig-global/o/rt/libcompiler_rt.a" ] || fail "the o/ entry holding zig's libcompiler_rt.a was trimmed"
rc=0; ZIG_GLOBAL_CACHE_DIR="$tmp/own-zig" "$BASH" "$s" --only runtime >/dev/null 2>&1 || rc=$?
[ $rc = 0 ] && [ "$(ls -A "$tmp/own-zig/o" | wc -l | tr -d ' ')" = 2001 ] || fail "a caller-set ZIG_GLOBAL_CACHE_DIR was trimmed (exit $rc)"
rc=0; "$BASH" "$s" --jobs 0 >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "--jobs 0 exited $rc, not 2"
rc=0; "$BASH" "$s" --only nope >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "--only nope exited $rc, not 2"

# units.tsv (spec 020 T3): a row per part in part order, tab-separated <part>\t<outcome>\t<tests>\t<seconds>, the tests counted
# from the part's own output, a skip row for a part --skip leaves out or --only excludes. Every part but golden passes or is
# skipped, so the run keeps its log directory and the rows can be read back; an all-pass run's directory (removed with its
# logs) is every case above that leaves no test.* behind.
tab="$(printf '\t')"
printf '#!/bin/sh\necho "passed lex/a"\necho "passed lex/b"\necho "failed run/c"\nexit 1\n' > "$tmp/golden"; chmod +x "$tmp/golden"
printf '#!/bin/sh\necho "== src/lexer"\necho "◆ 2 passed · ✗ 1 failed · 0.9s"\necho "== lib/std/core"\necho "◆ 5 passed · 1.2s"\n' > "$tmp/bayan"; chmod +x "$tmp/bayan"
printf '#!/bin/sh\necho "PASS cli-build 4 cases"\necho "PASS cli-dist 2 cases"\n' > "$tmp/parity"; chmod +x "$tmp/parity"
printf '#!/bin/sh\necho "== scripts/ci/env.test.sh"\necho "env.test: all passed"\necho "script-tests: 1 passed (bash 3.2.57)"\n' > "$tmp/scripts"; chmod +x "$tmp/scripts"
printf '#!/bin/sh\necho "7 ok, 0 failed, 1 skipped"\n' > "$tmp/runtime"; chmod +x "$tmp/runtime"
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --skip parity --jobs 3 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing run: $out" ;; esac
[ -f "$logs/units.tsv" ] || fail "the failing run wrote no units.tsv in $logs: $out"
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing golden part exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | wc -l | tr -d ' ')" = 5 ] || fail "units.tsv has $(printf '%s\n' "$rows" | wc -l) rows, not one per part: $rows"
[ "$(printf '%s\n' "$rows" | cut -f 1 | tr '\n' ' ')" = "golden bayan parity scripts runtime " ] || fail "units.tsv rows are not one per part in part order: $rows"
n=0
while IFS= read -r row; do
  n=$((n + 1))
  printf '%s\n' "$row" | awk -F '\t' 'NF != 4 { exit 1 }' || fail "units.tsv row $n does not have four tab-separated fields: $row"
  printf '%s\n' "$row" | awk -F '\t' '$2 !~ /^(pass|fail|skip|timeout|crash)$/ { exit 1 }' \
    || fail "units.tsv row $n's outcome is not pass, fail, skip, timeout or crash: $row"
  printf '%s\n' "$row" | awk -F '\t' '$4 !~ /^[0-9]+$/ || $3 !~ /^[0-9]+$/ { exit 1 }' \
    || fail "units.tsv row $n's tests or seconds is not a whole number: $row"
done <<<"$rows"
grep -qx "golden${tab}fail${tab}3${tab}[0-9]*" <<<"$rows" || fail "the failing golden part has no fail row with its case count: $rows"
grep -qx "bayan${tab}pass${tab}8${tab}[0-9]*" <<<"$rows" || fail "the bayan part's row does not count its two module summaries: $rows"
grep -qx "parity${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part --skip left out has no skip row: $rows"
grep -qx "scripts${tab}pass${tab}1${tab}[0-9]*" <<<"$rows" || fail "the scripts part's row does not take its count from script-tests' own line: $rows"
grep -qx "runtime${tab}pass${tab}8${tab}[0-9]*" <<<"$rows" || fail "the runtime part's row does not sum its ok, failed and skipped: $rows"

# --only leaves the other parts out with skip rows; the runtime part fails without run.sh's summary line, so its row counts the
# ok/FAIL/skip lines of its own output.
printf '#!/bin/sh\necho "ok io-run-posix"\necho "FAIL std-fs-cases.c: exit 3"\necho "skip cov-flush.c: no counters"\nexit 4\n' > "$tmp/runtime"; chmod +x "$tmp/runtime"
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --only runtime 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/runtime\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing run: $out" ;; esac
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing runtime part exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | wc -l | tr -d ' ')" = 5 ] || fail "an --only run has $(printf '%s\n' "$rows" | wc -l) rows, not one per part: $rows"
grep -qx "runtime${tab}fail${tab}3${tab}[0-9]*" <<<"$rows" || fail "the runtime part's row does not count its ok, FAIL and skip lines: $rows"
for p in golden bayan parity scripts; do
  grep -qx "$p${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part --only excluded has no skip row: $rows"
done

# A part skip() routes out (parity and scripts on Windows; runtime with no C compiler cannot be faked here) still gets a skip row
# when --only excludes it or --skip leaves it out: a fake uname first in PATH makes os=windows, and with their stub variables empty
# both route through skip(), whose guards sit before the row.
mkdir -p "$tmp/bin"
printf '#!/bin/sh\necho MINGW64_NT-10.0-19045\n' > "$tmp/bin/uname"; chmod +x "$tmp/bin/uname"
rm -f "$tmp"/*.args; stub golden 1; stub bayan 0; stub runtime 0
rc=0; out="$(PATH="$tmp/bin:$PATH" TEST_SH_PARITY= TEST_SH_SCRIPTS= "$BASH" "$s" --only golden 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing windows run: $out" ;; esac
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing golden part on windows exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | wc -l | tr -d ' ')" = 5 ] || fail "a windows --only run has $(printf '%s\n' "$rows" | wc -l) rows, not one per part: $rows"
for p in bayan parity scripts runtime; do
  grep -qx "$p${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part skip() skipped on windows has no skip row under --only: $rows"
done
rm -f "$tmp"/*.args
rc=0; out="$(PATH="$tmp/bin:$PATH" TEST_SH_PARITY= TEST_SH_SCRIPTS= "$BASH" "$s" --skip scripts 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing windows run: $out" ;; esac
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing golden part on windows exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | cut -f 1 | tr '\n' ' ')" = "golden bayan parity scripts runtime " ] \
  || fail "a windows --skip run's rows are not one per part in part order: $rows"
grep -qx "parity${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part skip() skipped on windows has no skip row: $rows"
grep -qx "scripts${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part skip() skipped on windows has no skip row under --skip: $rows"
rm -rf "$tmp/bin"
for p in golden bayan parity scripts runtime; do stub "$p" 0; done

echo "test.test: all passed"

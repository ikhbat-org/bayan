#!/usr/bin/env bash
# Plan 020 step 3: the golden run/ cases through $BAYAN_EXE with the runtime and program built by the Fil-C clang (install-filc.sh,
# or $FILC_CC), via cc-wrap.sh, in tmp/hardening/filc-cell/ (the golden runner's child cache is $PWD/tmp/cache). First an audit
# pass over the runtime C for constructs Fil-C treats badly (inline asm, pointer/integer casts). A finding is a case whose exit
# differs from its expected one (the case's .exitcode, else 0) and whose own stderr names Fil-C: the golden runner keeps no program
# stderr, so each run/ case is also built and run by differential.sh's run_case (sourced, run through its `--case`), which records
# the program's stderr under the cell's out/. The marker is the case-insensitive extended regex "filc (panic|safety)" (Fil-C's
# "filc panic"/"filc safety error" text). A case that did not build (a compile error) is not a finding, nor is Fil-C's abort():
# exit 133 with "filc user error: abort() called" and no safety error, where the case expects SIGABRT's 134.
# Output: audit count, golden counts, finding names (also in log/findings.txt), cases that did not build under Fil-C (also in
# log/unbuilt.txt), cases that stopped at the runtime's "fibers are not supported" stub (also in log/unchecked.txt); logs in the
# cell dir. Exits 0 when every case built and none is a finding (unchecked fiber-stub cases are visibly listed and excluded until
# Fil-C has a fiber backend; pass --strict-fibers to fail exit 3 on unchecked > 0), 3 when a case is a finding or did not build,
# 1 on harness failure, 2 on usage.
# Excluded (spec 023, docs/RELEASING.md): the run/extern-c-* cases. Their C binds each extern function or constant to the
# raw C symbol with an asm label (`__asm__("abs")`), and Fil-C gives the code it checks symbol names of its own, so the
# label links past Fil-C's checks or not at all. They are named on an `excluded` line and left out of every count.
# Marker (decision 031): a run/ case with a `<case>.filc-no-fibers` sidecar (an empty file beside its .exitcode) is not built or
# run here and is counted in no total; a `filc: excluded N (no Fil-C fiber backend: ...)` line with `  excluded <case>` rows names
# them. The runtime has no fiber backend under Fil-C yet (the pthread fiber backend is a 0.5.7 item). A sidecar, not a `// filc:`
# comment, because a header line would shift every #line and diagnostic in the expected output. An unmarked case that reaches the
# fiber stub is still `fibers unchecked` and exits 3.
# --compiler (owner 2026-12-08, option A, nightly on wp1): checks the compiler itself instead. scripts/bootstrap-build.sh with
# CC=<Fil-C clang> builds bootstrap/bayan.c under Fil-C (stage 0), and stage 0 builds src/driver (stage 1, the compiler compiling
# itself under Fil-C); then stage 0 runs the golden suite (--only filter, default every case) with the system C compiler for the
# programs. Logs in tmp/hardening/filc-compiler/. Exits 0 when both stages built and every golden case passed with no Fil-C
# marker or fiber-stub line in the logs, 3 otherwise (the reason and the failed case names are printed), 1, 2 as above.

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
# Plan 033: these cells run with the process memory ceiling off (a run/ case's own env file still sets one).
export BAYAN_MAX_MEMORY=0
wrap="$root/scripts/hardening/cc-wrap.sh"
# shellcheck source=differential.sh
source "$root/scripts/hardening/differential.sh"
usage() { echo "usage: BAYAN_EXE=<driver> $0 [--only <case filter>] [--strict-fibers] (default filter run/) | $0 --compiler [--only <case filter>]" >&2; exit 2; }
only="run/"; compiler=0; strict_fibers=0
while [ $# -gt 0 ]; do
    case "$1" in
        --only) [ $# -ge 2 ] || usage; only=$2; shift ;;
        --compiler) compiler=1 ;;
        --strict-fibers) strict_fibers=1 ;;
        *) usage ;;
    esac
    shift
done
if [ $compiler = 0 ]; then
    [ -n "$BAYAN_EXE" ] || usage
    [ -x "$BAYAN_EXE" ] || { echo "filc: BAYAN_EXE ($BAYAN_EXE) is not an executable: build the driver first" >&2; exit 1; }
    case "$BAYAN_EXE" in /*) ;; *) BAYAN_EXE="$PWD/$BAYAN_EXE" ;; esac
    export BAYAN_EXE
fi

cc="$FILC_CC"
if [ -z "$cc" ]; then
    cc=$(bash "$root/scripts/hardening/install-filc.sh") || { echo "filc: install-filc.sh failed" >&2; exit 1; }
fi
[ -x "$cc" ] || { echo "filc: $cc is not an executable" >&2; exit 1; }

if [ $compiler = 1 ]; then
    [ "$only" != "run/" ] || only=""
    dir="$root/tmp/hardening/filc-compiler"
    rm -rf "$dir"; mkdir -p "$dir/log" "$dir/cache"
    marker='filc (panic|safety)|fibers are not supported on this target'
    s1=$(CC="$cc" bash "$root/scripts/bootstrap-build.sh" --out "$dir/build" 2>"$dir/log/build.txt"); rc=$?
    [ $rc != 2 ] || { echo "filc: bootstrap-build.sh usage error, see $dir/log/build.txt"; exit 1; }
    if [ $rc != 0 ]; then
        echo "filc: compiler did not build under Fil-C: $(grep -v '^env-check:' "$dir/log/build.txt" | head -n 1)"
        grep -hiE "$marker" "$dir/build/stage0.log" "$dir/build/stage1.log" 2>/dev/null | head -n 5 | sed 's/^/  /'
        exit 3
    fi
    s0="$dir/build/bayan-stage0"
    echo "filc: compiler built under Fil-C ($s0) and built src/driver ($s1)"
    (cd "$dir" && env BAYAN_CACHE="$dir/cache" BAYAN_EXE="$s0" "$s0" test "$root/tests/cases" --only "$only" --jobs 4) >"$dir/log/golden.txt" 2>&1
    rc=$?
    gp=$(grep -c '^passed ' "$dir/log/golden.txt")
    gf=$(grep -c '^failed \|^timed out ' "$dir/log/golden.txt")
    if [ "$gp" = 0 ] && [ "$gf" = 0 ]; then
        echo "filc: the golden runner did not run (exit $rc), see $dir/log/golden.txt"; tail -n 3 "$dir/log/golden.txt"
        exit 3
    fi
    hits=$(grep -ciE "$marker" "$dir/log/golden.txt" "$dir/build/stage1.log" | awk -F: '{ s += $NF } END { print s + 0 }')
    echo "filc: compiler golden $gp passed, $gf failed; Fil-C or fiber-stub lines $hits"
    sed -nE "s/^(failed|timed out) /  golden \1 /p" "$dir/log/golden.txt"
    grep -hiE "$marker" "$dir/log/golden.txt" "$dir/build/stage1.log" | head -n 5 | sed 's/^/  /'
    [ "$gf" = 0 ] && [ "$hits" = 0 ] && [ $rc = 0 ] || exit 3
    exit 0
fi

dir="$root/tmp/hardening/filc-cell"
rm -rf "$dir"; mkdir -p "$dir/log" "$dir/cache"

files=""
for f in "$root/runtime/bayan-rt.c" "$root/bootstrap/bayan-rt.c"; do [ -f "$f" ] && files="$files $f"; done
[ -z "$files" ] || grep -n -E '__asm__|asm *\(|\(u?intptr_t\)|\(size_t\) *\(?[a-z_]*\*' $files >"$dir/log/audit.txt"
audit=$(wc -l <"$dir/log/audit.txt" 2>/dev/null | tr -d ' ')
echo "filc: audit ${audit:-0} lines (see $dir/log/audit.txt)"

# Cases with a `<case>.filc-no-fibers` sidecar (no Fil-C fiber backend yet): left out of every count like extern-c.
: >"$dir/log/nofibers.txt"
list_cases | LC_ALL=C sort | while read -r n f; do
    [ -f "${f%.byn}.filc-no-fibers" ] && case "run/$n" in *"$only"*) echo "run/$n" >>"$dir/log/nofibers.txt" ;; esac
done
# The golden runner has no skip list but takes several --only filters (substring of kind/name): with marked cases, it is given each
# unmarked run/ case instead of $only, so a marked case is not built or run by it either.
onlys=(--only "$only")
if [ -s "$dir/log/nofibers.txt" ]; then
    onlys=()
    while read -r n f; do
        [ -f "${f%.byn}.filc-no-fibers" ] || case "run/$n" in *"$only"*) onlys+=(--only "run/$n") ;; esac
    done < <(list_cases | LC_ALL=C sort)
fi
if [ ${#onlys[@]} = 0 ]; then : >"$dir/log/golden.txt"; rc=0; else
(cd "$dir" && env BAYAN_CC="$wrap" HARDEN_CC="$cc" HARDEN_STRIP="" BAYAN_CC_TIMEOUT_S=1800 BAYAN_CACHE="$dir/cache" \
    "$BAYAN_EXE" test "$root/tests/cases" "${onlys[@]}" --jobs 4) >"$dir/log/golden.txt" 2>&1
rc=$?
fi
excluded='run/extern-c-'
{ echo " $excluded"; sed 's/^.*$/ & *$/' "$dir/log/nofibers.txt"; } >"$dir/log/skip.re"
gp=$(grep '^passed ' "$dir/log/golden.txt" | grep -vc -f "$dir/log/skip.re")
gf=$(grep '^failed \|^timed out ' "$dir/log/golden.txt" | grep -vc -f "$dir/log/skip.re")
if [ "$gp" = 0 ] && [ "$gf" = 0 ] && [ $rc != 0 ]; then
    echo "filc: the golden runner did not run (exit $rc), see $dir/log/golden.txt"; tail -n 3 "$dir/log/golden.txt"
    exit 1
fi
selected="$dir/selected.txt"
mkdir -p "$dir/rec" "$dir/out" "$dir/run" "$dir/run-build"
: >"$dir/log/excluded.txt"
list_cases | LC_ALL=C sort | while read -r n f; do
    case "run/$n" in
        "$excluded"*) case "run/$n" in *"$only"*) echo "run/$n" >>"$dir/log/excluded.txt" ;; esac ;;
        *"$only"*)
            [ -f "${f%.byn}.filc-no-fibers" ] && continue
            head -n 2 "$f" | tr -d '\r' | grep -qx '// os: windows' || echo "$n $f" ;;
    esac
done >"$selected"
env BAYAN_CC="$wrap" HARDEN_CC="$cc" HARDEN_STRIP="" BAYAN_CC_TIMEOUT_S=1800 BAYAN_CACHE="$dir/cache" \
    xargs -n 2 -P 4 bash "$root/scripts/hardening/differential.sh" --case "$dir" <"$selected"
cat "$dir"/rec/* 2>/dev/null | LC_ALL=C sort >"$dir/records.tsv"
: >"$dir/log/findings.txt"; : >"$dir/log/unchecked.txt"
while IFS=$'\t' read -r c rc _; do
    case "$rc" in build|debug) continue ;; esac
    n=${c#run/}
    f=$(awk -v n="$n" '$1 == n { print $2 }' "$selected")
    want=0; [ -f "${f%.byn}.exitcode" ] && want=$(tr -d ' \r\n' <"${f%.byn}.exitcode")
    e="$dir/out/run_${n//\//_}.stderr"
    # The runtime has no fiber backend under Fil-C yet: a case that reached the stub ran no fiber code, whatever its exit (a
    # case expecting 134 would otherwise pass through the abort exemption below unchecked).
    if grep -qF 'fibers are not supported on this target' "$e" 2>/dev/null; then echo "$c" >>"$dir/log/unchecked.txt"; continue; fi
    [ "$rc" != "$want" ] || continue
    # Fil-C reports abort() as exit 133 with "filc user error: abort() called" (and "filc panic: user thwarted themselves."),
    # where a native build gets SIGABRT's 134: a panic case doing that is the expected abort, unless a safety error came first.
    if [ "$want" = 134 ] && [ "$rc" = 133 ] && grep -qF 'filc user error: abort() called' "$e" && ! grep -qi 'filc safety' "$e"; then
        continue
    fi
    grep -qiE 'filc (panic|safety)' "$e" && echo "$c" >>"$dir/log/findings.txt"
done <"$dir/records.tsv"
findings=$(wc -l <"$dir/log/findings.txt" | tr -d ' ')
awk -F'\t' '$2 == "build" { print $1 }' "$dir/records.tsv" >"$dir/log/unbuilt.txt"
unbuilt=$(wc -l <"$dir/log/unbuilt.txt" | tr -d ' ')
unchecked=$(wc -l <"$dir/log/unchecked.txt" | tr -d ' ')
echo "filc: golden $gp passed, $gf failed; findings $findings; did not build $unbuilt; fibers unchecked $unchecked"
echo "filc: excluded $(wc -l <"$dir/log/excluded.txt" | tr -d ' ') (extern C asm labels, see the header)"
echo "filc: excluded $(wc -l <"$dir/log/nofibers.txt" | tr -d ' ') (no Fil-C fiber backend: the pthread fiber backend is a 0.5.7 item, see the header)"
grep -v -f "$dir/log/skip.re" "$dir/log/golden.txt" | sed -nE "s/^(failed|timed out) /  golden \1 /p"
sed 's/^/  excluded /' "$dir/log/excluded.txt" "$dir/log/nofibers.txt"
sed 's/^/  finding /' "$dir/log/findings.txt"
sed 's/^/  unbuilt /' "$dir/log/unbuilt.txt"
sed 's/^/  unchecked /' "$dir/log/unchecked.txt"
# A case Fil-C cannot build was never checked; any Fil-C finding fails the gate. Fiber-stub cases are visibly reported as
# unchecked (no Fil-C fiber backend yet) and only fail exit 3 under --strict-fibers.
[ "$findings" = 0 ] && [ "$unbuilt" = 0 ] && { [ $strict_fibers = 0 ] || [ "$unchecked" = 0 ]; } || exit 3
exit 0

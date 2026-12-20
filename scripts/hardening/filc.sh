#!/usr/bin/env bash
# Plan 020 step 3: the golden run/ cases through $BAYAN_EXE with the runtime and program built by the Fil-C clang (install-filc.sh,
# or $FILC_CC), via cc-wrap.sh, in tmp/hardening/filc-cell/ (the golden runner's child cache is $PWD/tmp/cache). First an audit
# pass over the runtime C for constructs Fil-C treats badly (inline asm, pointer/integer casts). A finding is a case whose exit
# differs from its expected one (the case's .exitcode, else 0) and whose own stderr names Fil-C: the golden runner keeps no program
# stderr, so each run/ case is also built and run by differential.sh's run_case (sourced, run through its `--case`), which records
# the program's stderr under the cell's out/. The marker is the case-insensitive extended regex "filc (panic|safety)" (Fil-C's
# "filc panic"/"filc safety error" text). A case that did not build (a compile error) is not a finding, nor is Fil-C's abort():
# exit 133 with "filc user error: abort() called" and no safety error, where the case expects SIGABRT's 134.
# Normalized (0.5.7, run 50257101726: 286 golden failures with 0 findings): every program here, golden and differential, links
# filc-abort.c (cc-wrap.sh $HARDEN_LINK_ONLY), an abort() that dies of SIGABRT (134) without the Fil-C trailer, because Fil-C's
# libc reports a user abort() as a Fil-C panic (the trailer on stderr, exit 133) and every Bayān panic and trap ends in abort():
# 103 cases expecting a panic differed from their .stderr/.exitcode on that alone. Fil-C's safety errors do not go through
# abort() and keep their text and exit 133. The differential pass also runs `// mode: debug` cases (differential.sh
# $DIFF_RUN_DEBUG) and looks for the fiber stub on a .test.byn case's stdout (its runner prints a test's panic there), so a debug or
# test case that reaches the stub is unchecked too; an unchecked case's golden result is the stub's panic and is dropped from the
# golden counts by exact name, like a marked case (162 + 9 debug + 12 .test.byn = 183 in that run).
# Output: audit count, golden counts, finding names (also in log/findings.txt), cases that did not build under Fil-C (also in
# log/unbuilt.txt), cases that stopped at the runtime's "fibers are not supported" stub (also in log/unchecked.txt); logs in the
# cell dir. Exits 0 when every case built and none is a finding (unchecked fiber-stub cases are visibly listed and excluded until
# Fil-C has a fiber backend; pass --strict-fibers to fail exit 3 on unchecked > 0), 3 when a case is a finding or did not build,
# 1 on harness failure, 2 on usage.
# Excluded (spec 023, docs/RELEASING.md): the run/extern-c-* cases. Their C binds each extern function or constant to the
# raw C symbol with an asm label (`__asm__("abs")`), and Fil-C gives the code it checks symbol names of its own, so the
# label links past Fil-C's checks or not at all. They are named on an `excluded` line and left out of every count.
# Marker `<case>.filc-slow` (a one-line reason, may be empty, beside the .byn): same handling for a case too slow under Fil-C's
# runtime (the 2,000-iteration leak shapes time out at the golden runner's 120 s); it is named on an `  excluded <case> (too slow
# under Fil-C: <reason>)` row and counted in no total. The ASan/LSan leak-shape gate (sanitize.sh --leak-shapes) covers those.
# Marker (decision 031): a run/ case with a `<case>.filc-no-fibers` sidecar (an empty file beside its .exitcode) is not built or
# run here and is counted in no total; a `filc: excluded N (no Fil-C fiber backend: ...)` line with `  excluded <case>` rows names
# them (each `  excluded <case> (<reason>)` row says why). The runtime has no fiber backend under Fil-C yet (the pthread fiber backend is a 0.5.7 item). A sidecar, not a `// filc:`
# comment, because a header line would shift every #line and diagnostic in the expected output. An unmarked case that reaches the
# fiber stub is still `fibers unchecked` and exits 3. The golden runner's --only is a substring filter and cannot skip a case, so a
# marked case is still built and run there (stage 0 has no exact skip; the default run/ filter selects them all); its result is dropped
# from the golden counts, the failure list and the findings by exact name, never by prefix or regex, and any filter is accepted.
# --compiler (owner 2026-12-08, option A, nightly on wp1): checks the compiler itself instead. scripts/bootstrap-build.sh with
# CC=<Fil-C clang> builds bootstrap/bayan.c under Fil-C (stage 0), and stage 0 builds src/driver (stage 1, the compiler compiling
# itself under Fil-C); then stage 0 runs the golden suite (--only filter, default every case) with the system C compiler for the
# programs. Logs in tmp/hardening/filc-compiler/. Exits 0 when both stages built and every golden case passed with no Fil-C
# marker or fiber-stub line in the logs, 3 otherwise (the reason and the failed case names are printed), 1, 2 as above.

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
# Plan 033: these cells run with the process memory ceiling off (a run/ case's own env file still sets one).
export BAYAN_MAX_MEMORY=0
wrap="$root/scripts/hardening/cc-wrap.sh"
shim="$root/scripts/hardening/filc-abort.c"
# shellcheck source=differential.sh
source "$root/scripts/hardening/differential.sh"
excluded='run/extern-c-'
# Golden runner log lines (golden.byn goldenPrint): `passed <kind>/<name>`, `failed <kind>/<name>` or `timed out <kind>/<name>`, each
# detail line indented 4 spaces. filc_golden_tally <log> <file of excluded case names, one per line> <excluded name prefix> <mode>:
# mode `count` prints `<passed> <failed>`, `failures` prints the `failed <name>`/`timed out <name>` lines; a result is dropped when its
# name is exactly one of the file's lines or starts with the prefix (never a substring or regex match: `run/foo` leaves `run/foo-bar`).
filc_golden_tally() {
    awk -v prefix="$3" -v mode="$4" '
        FILENAME == ARGV[1] { skip[$0] = 1; next }
        { st = ""; if (index($0, "passed ") == 1) { st = "passed"; n = substr($0, 8) }
          else if (index($0, "failed ") == 1) { st = "failed"; n = substr($0, 8) }
          else if (index($0, "timed out ") == 1) { st = "failed"; n = substr($0, 11) }
          if (st == "" || (n in skip) || (prefix != "" && index(n, prefix) == 1)) next
          if (st == "passed") p++; else { f++; fl[++k] = $0 } }
        END { if (mode == "count") print p + 0, f + 0; else for (i = 1; i <= k; i++) print fl[i] }' "$2" "$1"
}
# stdin: `<name> <file>` lines of list_cases. Succeeds when some run/<name> contains $1, is not marked (its names are in file $2) and
# is unmarked.
filc_any_checked() {
    local n f
    while read -r n f; do
        case "run/$n" in *"$1"*) grep -qxF "run/$n" "$2" || return 0 ;; esac
    done
    return 1
}
# <extern-c list> <no-fiber list> [<slow list>: `<case>\t<reason>` rows]: one `  excluded <case> (<reason>)` row per case.
filc_excluded_lines() {
    sed 's/$/ (extern C asm labels)/; s/^/  excluded /' "$1"
    sed 's/$/ (no Fil-C fiber backend)/; s/^/  excluded /' "$2"
    [ -z "$3" ] || awk -F'\t' '{ r = $2; if (r == "") r = "covered by the ASan/LSan leak-shape gate"; print "  excluded " $1 " (too slow under Fil-C: " r ")" }' "$3"
}
[ "${BASH_SOURCE[0]}" = "$0" ] || return 0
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
: >"$dir/log/nofibers.txt"; : >"$dir/log/slow.txt"
list_cases | LC_ALL=C sort | while read -r n f; do
    [ -f "${f%.byn}.filc-no-fibers" ] && case "run/$n" in *"$only"*) echo "run/$n" >>"$dir/log/nofibers.txt" ;; esac
    [ -f "${f%.byn}.filc-slow" ] && case "run/$n" in *"$only"*) printf 'run/%s\t%s\n' "$n" "$(head -n 1 "${f%.byn}.filc-slow" | tr -d '\r')" >>"$dir/log/slow.txt" ;; esac
done
# Both kinds of marked case are dropped from the golden tally and skipped by the differential part.
cut -f1 "$dir/log/slow.txt" | cat "$dir/log/nofibers.txt" - >"$dir/log/marked.txt"
# The golden runner has no skip list and --only is a substring filter of `kind/name` (src/driver/test.byn t11Matches: `run/fiber`
# also selects `run/fiber-sleep`), so no --only form can leave a marked case out. It gets $only once and the marked and extern-c
# cases it ran are dropped from its log by exact name (filc_golden_tally). It is skipped when $only names only run/ cases and all
# of them are marked.
if [ -s "$dir/log/marked.txt" ] && [ "${only#run/}" != "$only" ] && ! list_cases | LC_ALL=C sort | filc_any_checked "$only" "$dir/log/marked.txt"; then
    : >"$dir/log/golden.txt"; rc=0
else
(cd "$dir" && env BAYAN_CC="$wrap" HARDEN_CC="$cc" HARDEN_STRIP="" HARDEN_LINK_ONLY="$shim" BAYAN_CC_TIMEOUT_S=1800 BAYAN_CACHE="$dir/cache" \
    "$BAYAN_EXE" test "$root/tests/cases" --only "$only" --jobs 4) >"$dir/log/golden.txt" 2>&1
rc=$?
fi
# "did not run" is the runner printing no result line at all; a log whose every result was a marked or extern-c case (dropped
# above) is a run, not a failure of the harness.
raw=$(grep -cE '^(passed|failed|timed out) ' "$dir/log/golden.txt")
if [ "$raw" = 0 ] && [ $rc != 0 ]; then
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
            [ -f "${f%.byn}.filc-no-fibers" ] || [ -f "${f%.byn}.filc-slow" ] && continue
            head -n 2 "$f" | tr -d '\r' | grep -qx '// os: windows' || echo "$n $f" ;;
    esac
done >"$selected"
env BAYAN_CC="$wrap" HARDEN_CC="$cc" HARDEN_STRIP="" HARDEN_LINK_ONLY="$shim" DIFF_RUN_DEBUG=1 BAYAN_CC_TIMEOUT_S=1800 \
    BAYAN_CACHE="$dir/cache" xargs -n 2 -P 4 bash "$root/scripts/hardening/differential.sh" --case "$dir" <"$selected"
cat "$dir"/rec/* 2>/dev/null | LC_ALL=C sort >"$dir/records.tsv"
: >"$dir/log/findings.txt"; : >"$dir/log/unchecked.txt"
while IFS=$'\t' read -r c rc _; do
    case "$rc" in build|debug) continue ;; esac
    n=${c#run/}
    f=$(awk -v n="$n" '$1 == n { print $2 }' "$selected")
    want=0; [ -f "${f%.byn}.exitcode" ] && want=$(tr -d ' \r\n' <"${f%.byn}.exitcode")
    e="$dir/out/run_${n//\//_}.stderr" o="$dir/out/run_${n//\//_}.stdout"
    # The runtime has no fiber backend under Fil-C yet: a case that reached the stub ran no fiber code, whatever its exit (a
    # case expecting 134 would otherwise pass through the abort exemption below unchecked). A .test.byn case's test runner
    # reports a test's panic on its stdout.
    if grep -qF 'fibers are not supported on this target' "$e" "$o" 2>/dev/null; then echo "$c" >>"$dir/log/unchecked.txt"; continue; fi
    [ "$rc" != "$want" ] || continue
    # Fil-C reports abort() as exit 133 with "filc user error: abort() called" (and "filc panic: user thwarted themselves."),
    # where a native build gets SIGABRT's 134: a panic case doing that is the expected abort, unless a safety error came first.
    if [ "$want" = 134 ] && [ "$rc" = 133 ] && grep -qF 'filc user error: abort() called' "$e" && ! grep -qi 'filc safety' "$e"; then
        continue
    fi
    grep -qiE 'filc (panic|safety)' "$e" && echo "$c" >>"$dir/log/findings.txt"
done <"$dir/records.tsv"
findings=$(wc -l <"$dir/log/findings.txt" | tr -d ' ')
# Golden results of the marked and the unchecked (fiber-stub) cases are dropped by exact name: an unchecked case's golden result
# is the stub's panic, not its expected output, and it is listed (and fails --strict-fibers) as unchecked instead.
LC_ALL=C sort -u "$dir/log/marked.txt" "$dir/log/unchecked.txt" >"$dir/log/golden-dropped.txt"
read -r gp gf < <(filc_golden_tally "$dir/log/golden.txt" "$dir/log/golden-dropped.txt" "$excluded" count)
awk -F'\t' '$2 == "build" { print $1 }' "$dir/records.tsv" >"$dir/log/unbuilt.txt"
unbuilt=$(wc -l <"$dir/log/unbuilt.txt" | tr -d ' ')
unchecked=$(wc -l <"$dir/log/unchecked.txt" | tr -d ' ')
echo "filc: golden $gp passed, $gf failed; findings $findings; did not build $unbuilt; fibers unchecked $unchecked"
echo "filc: excluded $(wc -l <"$dir/log/excluded.txt" | tr -d ' ') (extern C asm labels, see the header)"
echo "filc: excluded $(wc -l <"$dir/log/nofibers.txt" | tr -d ' ') (no Fil-C fiber backend: the pthread fiber backend is a 0.5.7 item, see the header)"
filc_golden_tally "$dir/log/golden.txt" "$dir/log/golden-dropped.txt" "$excluded" failures | sed 's/^/  golden /'
echo "filc: excluded $(wc -l <"$dir/log/slow.txt" | tr -d ' ') (too slow under Fil-C: .filc-slow sidecars, see the header)"
filc_excluded_lines "$dir/log/excluded.txt" "$dir/log/nofibers.txt" "$dir/log/slow.txt"
sed 's/^/  finding /' "$dir/log/findings.txt"
sed 's/^/  unbuilt /' "$dir/log/unbuilt.txt"
sed 's/^/  unchecked /' "$dir/log/unchecked.txt"
# A golden failure, a case Fil-C cannot build (never checked) or any Fil-C finding fails the gate. Fiber-stub cases are visibly reported as
# unchecked (no Fil-C fiber backend yet) and only fail exit 3 under --strict-fibers.
[ "$gf" = 0 ] && [ "$findings" = 0 ] && [ "$unbuilt" = 0 ] && { [ $strict_fibers = 0 ] || [ "$unchecked" = 0 ]; } || exit 3
exit 0

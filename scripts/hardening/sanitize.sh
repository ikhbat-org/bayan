#!/usr/bin/env bash
# Plan 020 step 2 (H4): the golden run/ cases through $BAYAN_EXE, and runtime/tests/run.sh, built through cc-wrap.sh with UBSan
# (pass 1 keeps the toolchain flags, pass 2 also strips -fwrapv) or ASan (no leak check, no stack use-after-return: panics longjmp).
# Each cell runs in tmp/hardening/<cell>/, so the golden runner's child BAYAN_CACHE (tmp/cache below the working directory) is
# fresh per cell. Sanitizer reports go to tmp/hardening/<cell>/log/san.<program>.<pid>; a finding is a report file holding
# `runtime error:` or `ERROR: AddressSanitizer`, and the golden programs are named run_<case>. Prints counts per cell and the
# failing names; full logs are under tmp/hardening/<cell>/log. Exits 0 when it ran, 1 when the harness could not run, 2 on usage, 3 (--lsan only) on a leak over its ratchet or an ASan finding.
# --lsan (plan 035; not in --all; Linux only, elsewhere `lsan: skipped`): the asan flags with the leak check on and
# LSAN_OPTIONS=exitcode=0, so a leak writes its report and the golden case still passes. Each report holding `ERROR: LeakSanitizer`
# has a `SUMMARY: ... <N> byte(s) leaked`; N is summed per program (run_<case> is <case>, a runtime test is runtime/<name>) and
# compared with scripts/hardening/lsan-ratchet.tsv ($HARDEN_LSAN_RATCHET): `<key>\t<bytes>` per line, no line is 0, no suppressions.
# Every --lsan run writes the measured per-key bytes (same format, skipped keys included) to tmp/lsan-measured.tsv ($HARDEN_LSAN_MEASURED),
# which the release leak-check job uploads. A `# skip <key>` comment line in the ratchet exempts that key from the comparison and the update.
# A key over its line is a finding, and with --lsan the exit is 3 when any key is over or the cell has an ASan finding (after
# printing everything). --lsan-update rewrites the file with the measured values of the keys that leak, never raising a row;
# --lsan-seed writes every measured key as measured (the deliberate baseline: raising a row is this flag or a hand edit, both
# seen in the diff). Both need the default filter: a partial run would drop the rows of the cases it did not run. Both also
# refuse (a message, no file write) when the run has a failed or unrun case, and --lsan-update when it has any finding (a leak
# over its row or an ASan error), so a row is only lowered or dropped for a program that ran to a normal exit.
# The lsan cell is a harness failure (exit 1, `harness` lines in the output) when a golden or runtime case failed, run.sh is
# missing, no program ran, a report holds `LeakSanitizer has encountered a fatal error`, or a ratchet row is not `<key>\t<bytes>`.
# Without a complete run (--only, or a failure) a row with no report is not printed as lower.
# The parsing and the comparison are in lsan-lib.sh, which sanitize.test.sh sources.
# The real compiler is $HARDEN_CC (default cc). On Linux both runners start under `setarch <arch> -R` (address randomization
# off, $HARDEN_SETARCH, default setarch, skipped when it cannot run): on wp1 WSL (kernel 6.18, gcc 12) 4 of 30 ASan starts of
# path-relative-cases.exe looped on `AddressSanitizer:DEADLYSIGNAL` and wrote 25 GB in 68 min; 0 of 30 with -R (2026-11-27). Each runner
# also runs under `ulimit -f` ($HARDEN_FSIZE blocks of 512 bytes, default 2000000, about 1 GB), so a loop stops at SIGXFSZ. Overrides
# for the tests: $HARDEN_DIR (default tmp/hardening), $HARDEN_RUNSH (default runtime/tests/run.sh).
usage() { echo "usage: BAYAN_EXE=<driver> $0 --ubsan|--asan|--lsan [--lsan-update|--lsan-seed]|--all [--only <case filter>] (default filter run/)" >&2; exit 2; }

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
# Plan 033: these cells run with the process memory ceiling off (a run/ case's own env file still sets one).
export BAYAN_MAX_MEMORY=0
wrap="$root/scripts/hardening/cc-wrap.sh"
base="${HARDEN_DIR:-$root/tmp/hardening}"
runsh="${HARDEN_RUNSH:-$root/runtime/tests/run.sh}"
fsize="${HARDEN_FSIZE:-2000000}"
ratchet="${HARDEN_LSAN_RATCHET:-$root/scripts/hardening/lsan-ratchet.tsv}"
measured="${HARDEN_LSAN_MEASURED:-$root/tmp/lsan-measured.tsv}"
. "$root/scripts/hardening/lsan-lib.sh"
norand=()
sa="${HARDEN_SETARCH:-setarch}"
if "$sa" "$(uname -m)" -R true >/dev/null 2>&1; then norand=("$sa" "$(uname -m)" -R); fi
[ -n "$BAYAN_EXE" ] || usage
modes=""; only="run/"; update=0
addmode() { case " $modes " in *" $1 "*) ;; *) modes="$modes $1" ;; esac; }
while [ $# -gt 0 ]; do
    case "$1" in
        --ubsan) addmode ubsan ;;
        --asan) addmode asan ;;
        --lsan) addmode lsan ;;
        --lsan-update) update=1 ;;
        --lsan-seed) update=2 ;;
        --all) addmode ubsan; addmode asan ;;
        --only) [ $# -ge 2 ] || usage; only=$2; shift ;;
        *) usage ;;
    esac
    shift
done
[ -n "$modes" ] || usage
case "$modes" in *lsan*) ;; *) [ $update = 0 ] || usage ;; esac
if [ $update != 0 ] && [ "$only" != "run/" ]; then
    echo "sanitize: --lsan-update and --lsan-seed rewrite the whole ratchet, so they need the default filter (got --only $only)" >&2; exit 2
fi
[ -x "$BAYAN_EXE" ] || { echo "sanitize: BAYAN_EXE ($BAYAN_EXE) is not an executable: build the driver first" >&2; exit 1; }
command -v ${HARDEN_CC:-cc} >/dev/null 2>&1 || { echo "sanitize: no C compiler ${HARDEN_CC:-cc} (set HARDEN_CC)" >&2; exit 1; }
case "$BAYAN_EXE" in /*) ;; *) BAYAN_EXE="$PWD/$BAYAN_EXE" ;; esac
export BAYAN_EXE

harness=0; lsan_rc=0
# cell <name> <extra flags> <stripped flags> <sanitizer options variable> <options> [<NAME=value for a second options variable>]
cell() {
    local name=$1 dir="$base/$1"
    rm -rf "$dir"; mkdir -p "$dir/log" "$dir/cache"
    local opts="$5:log_path=$dir/log/san:log_exe_name=1"
    (cd "$dir" && ulimit -f "$fsize" && exec ${norand[@]+"${norand[@]}"} env BAYAN_CC="$wrap" HARDEN_CFLAGS="$2" HARDEN_STRIP="$3" BAYAN_CACHE="$dir/cache" "$4=$opts" ${6:+"$6"} \
        "$BAYAN_EXE" test "$root/tests/cases" --only "$only" --jobs 4) >"$dir/log/golden.txt" 2>&1
    local rc=$?
    local gp gf
    gp=$(grep -c '^passed ' "$dir/log/golden.txt")
    gf=$(grep -c '^failed \|^timed out ' "$dir/log/golden.txt")
    if [ "$gp" = 0 ] && [ "$gf" = 0 ] && [ $rc != 0 ]; then
        echo "$name: the golden runner did not run (exit $rc), see $dir/log/golden.txt"; tail -n 3 "$dir/log/golden.txt"
        harness=1
    fi
    local rt="runtime skipped ($runsh missing)" rp=0 rf=0 rrc=0
    if [ -f "$runsh" ]; then
        (ulimit -f "$fsize" && exec ${norand[@]+"${norand[@]}"} env CC="$wrap" HARDEN_CFLAGS="$2" HARDEN_STRIP="$3" "$4=$opts" ${6:+"$6"} bash "$runsh") >"$dir/log/runtime.txt" 2>&1
        rrc=$?
        rp=$(grep -c '^ok ' "$dir/log/runtime.txt")
        rf=$(grep -c '^FAIL ' "$dir/log/runtime.txt")
        rt="runtime $rp ok, $rf failed"
    fi
    if [ "$name" = lsan ]; then
        local out hz complete=1 have=0 rc2=0
        [ -f "$runsh" ] && have=1
        hz=$(lsan_harness "$gp" "$gf" "$rp" "$rf" "$have" "$rrc" "$rc") || { complete=0; harness=1; }
        [ "$only" = "run/" ] || complete=0
        out=$(lsan_report "$dir/log" "$ratchet" "$update" "$complete") || rc2=$?
        [ ! -f "$dir/log/leaks.tsv" ] || { mkdir -p "$(dirname "$measured")"; cp "$dir/log/leaks.tsv" "$measured"; }
        [ $rc2 = 0 ] || { [ $rc2 = 1 ] && harness=1 || lsan_rc=3; }
        echo "$name: golden $gp passed, $gf failed; $rt; $(printf '%s\n' "$out" | head -n 1)"
        [ -z "$hz" ] || printf '%s\n' "$hz"
        printf '%s\n' "$out" | tail -n +2
        sed -nE "s/^(failed|timed out) /  golden \1 /p" "$dir/log/golden.txt"
        sed -n 's/^FAIL \([^:]*\).*/  runtime failed \1/p' "$dir/log/runtime.txt" 2>/dev/null
        return
    fi
    local reports
    reports=$(grep -lE 'runtime error:|ERROR: AddressSanitizer' "$dir"/log/san.* 2>/dev/null)
    local findings=0
    [ -z "$reports" ] || findings=$(printf '%s\n' "$reports" | wc -l | tr -d ' ')
    echo "$name: golden $gp passed, $gf failed; $rt; findings $findings"
    for f in $reports; do
        local prog=${f##*/san.}; prog=${prog%.*}
        echo "  finding ${prog#run_}: $(grep -m1 -E 'runtime error:|ERROR: AddressSanitizer' "$f" | cut -c1-160)"
    done
    sed -nE "s/^(failed|timed out) /  golden \1 /p" "$dir/log/golden.txt"
    sed -n 's/^FAIL \([^:]*\).*/  runtime failed \1/p' "$dir/log/runtime.txt" 2>/dev/null
}

for m in $modes; do
    case $m in
        ubsan)
            cell ubsan-wrapv "-fsanitize=undefined -fno-sanitize-recover=undefined" "" UBSAN_OPTIONS print_stacktrace=1
            cell ubsan-nowrapv "-fsanitize=undefined -fno-sanitize-recover=undefined" "-fwrapv" UBSAN_OPTIONS print_stacktrace=1 ;;
        asan)
            cell asan "-fsanitize=address" "" ASAN_OPTIONS detect_leaks=0:detect_stack_use_after_return=0:abort_on_error=0 ;;
        lsan)
            if [ "$(uname -s)" != Linux ]; then echo "lsan: skipped (LeakSanitizer needs Linux)"; continue; fi
            cell lsan "-fsanitize=address" "" ASAN_OPTIONS detect_leaks=1:detect_stack_use_after_return=0:abort_on_error=0 LSAN_OPTIONS=exitcode=0 ;;
    esac
done
[ $harness = 0 ] || exit 1
[ $lsan_rc = 0 ] || exit 3
exit 0

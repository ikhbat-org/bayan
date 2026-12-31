#!/usr/bin/env bash
# The corpus-wide theories of CoverageTests.cs, MutantSchemataTests.cs, OwnershipCheckerTests.cs and the emitted-C half of
# SelfhostDriverT8Tests over the `run` cases, through the self-hosted driver $BAYAN_EXE alone (spec 019 T30h item 2 and T30d, the
# nightly tier; laws-nightly.yml runs it, scripts/test.sh does not).
#   BAYAN_EXE=<driver> bash scripts/ci/nightly-modes.sh [--mode coverage|mutate|ownership|libc|bound]... [--only TEXT] [--limit N]
#                                                       [--jobs N] [--cases DIR]
# The cases are those of RunTests (`*.byn` at the top of DIR, default tests/cases/run, and `<dir>/main.byn`), ordinal order; --only
# keeps the names holding TEXT, --limit the first N of each mode. A flat case is built from a copy alone in a directory, as
# golden.byn does, since the driver compiles every file of a file's directory; a `*.test.byn` case is a one-module package; a
# `<dir>/main.byn` case is built in place, with `--package <dir>` when <dir> holds a package.byn (golden.byn goldenBuildArgs).
#   mutate     MutantZeroIsThePlainProgram: `build --schemata-files <every file of the case>`, run with BAYAN_MUTANT unset, `0` and
#              `x1` in an empty work directory with the case's .args and .stdin, against its .stdout, .stderr and .exitcode (a case
#              whose `// os:` line names the other OS is skipped). MutantZeroIsThePlainTestBinary: each test (`--test i`) of the
#              `test --mutate --run true` binary with BAYAN_MUTANT unset, `0` and `x1` against the plain `test` binary.
#   coverage   CoverageBuildIsThePlainProgram: `build --coverage`, run with BAYAN_COVERAGE unset and set (to a prefix in the
#              case's scratch directory) as mutate runs its build, against the same expected files; the set run must leave a
#              `cov.<pid>` counter file, a panic's too. CoverageBuildIsThePlainTestBinary: each test of the `test --coverage`
#              binary with BAYAN_COVERAGE unset and set against the plain one.
#   ownership  SafeAndFastCHaveNoChecker: the C of `build --emit-c` (a test case: `out/<mode>/<host>/c/main.c` of `test`) in
#              `safe` and `fast` holds no `byn_own_` (the debug checker's names, spec 003 R8; `byn_owned_new` and
#              `byn_owned_release` are the `Owned<T>` box of every mode, docs/design/2026-12-10-closures-on-owned-dyn.md).
#   libc       EmittedCHasOnlyInventoryExtensionTokens and EmittedCDirectLibcCallsAreListed: the C of `build --emit-c` in `debug`,
#              `safe` and `fast` (a test case: `out/safe/<host>/c/main.c` of `test`, the C# default mode) passes
#              `scripts/ci/libc-inventory-check.sh --emitted`, but for its "no emitted unit calls it" lines, which hold only for the
#              whole corpus: with no --only and no --limit, one more check over every unit reports them as `libc corpus`. As the
#              C# test, the top-level `*.byn` alone; the `<dir>/main.byn` cases are counted as left out.
#   bound      the golden runner bound of docs/memory-leaks.md rule 8 (src/driver/golden.byn, "a run over tests/cases keeps the
#              runner and each worker under 15 MB ...") over the full tests/cases tree: BAYAN_GOLDEN_BOUND_SHARD and
#              BAYAN_TEST_SHARD unset, BAYAN_TEST_TIMEOUT_MS 5 hours (a hosted runner took 889 s for one twelfth of the tree at
#              --jobs 3, so about 3 hours). The release memory gate samples shard 1/12 only (Decision 2026-11-20, Fable for the
#              owner). Not a default mode and not per case (--only, --limit and --cases do not apply): laws-nightly.yml runs it in
#              a job of its own. Its output goes to tmp/nightly-modes/bound.log.
# Live output (flushed as it happens, safe to `tail -f`): `nightly-modes: <mode> start, N cases`; `nightly-modes: <mode> i/N done, F
# failed, elapsed Ts` at least every 25 cases or 60 s (NIGHTLY_MODES_EVERY, NIGHTLY_MODES_HEARTBEAT_S); each failure as it happens
# (`nightly-modes: FAIL <mode> <kind>/<case>: <first line>`); `nightly-modes: <mode> finished ... in Ts` per mode, then the counts
# of each mode. bound prints a heartbeat every 60 s with its elapsed time, the RSS of the driver and its children, and the last line
# of its log. Everything goes under tmp/nightly-modes/. Each run of a built
# program or test binary is killed after 120 s times BAYAN_TEST_TIME_SCALE (CoverageTests.cs:49 and MutantSchemataTests.cs:72
# `TestTime.Scale(120_000)`), each driver run after BAYAN_CC_TIMEOUT_S seconds, default 600 (Toolchain.cs:146 `CompileTimeout`);
# a killed run fails its case as `<program> timed out after N s`. The bound mode has its own BAYAN_TEST_TIMEOUT_MS.
# Exit 0 when no case failed, 1 when one did, 2 on a usage error. bash 3.2.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root" || exit 2

usage() { echo "nightly-modes.sh: $1 (--mode coverage|mutate|ownership|libc|bound, --only TEXT, --limit N, --jobs N, --cases DIR)" >&2; exit 2; }
modes=(); only=""; limit=0; jobs=1; cases=tests/cases/run
while [ $# -gt 0 ]; do
  case $1 in
    (--mode) [ $# -ge 2 ] || usage "--mode expects a mode"
      case $2 in (coverage|mutate|ownership|libc|bound) modes+=("$2") ;; (*) usage "unknown mode '$2'" ;; esac; shift 2 ;;
    (--only) [ $# -ge 2 ] || usage "--only expects text"; only=$2; shift 2 ;;
    (--limit|--jobs) [ $# -ge 2 ] || usage "$1 expects a number"
      case $2 in (''|*[!0-9]*) usage "$1 expects a number, not '$2'" ;; esac
      if [ "$1" = --limit ]; then limit=$2; else jobs=$2; fi; shift 2 ;;
    (--cases) [ $# -ge 2 ] && [ -d "$2" ] || usage "--cases expects a directory"; cases=$2; shift 2 ;;
    (*) usage "unexpected argument '$1'" ;;
  esac
done
[ "$jobs" -gt 0 ] || usage "--jobs expects a number above 0"
[ ${#modes[@]} -gt 0 ] || modes=(coverage mutate ownership libc)
[ -n "${BAYAN_EXE:-}" ] && [ -x "$BAYAN_EXE" ] || { echo "nightly-modes.sh: BAYAN_EXE names no driver ('${BAYAN_EXE:-}')" >&2; exit 2; }
exe=$(cd "$(dirname "$BAYAN_EXE")" && pwd)/$(basename "$BAYAN_EXE")
# bound alone reads no case directory (--cases does not apply to it), so a checkout without tests/cases/run is fine
case " ${modes[*]} " in
  (" bound ") ;;
  (*) [ -d "$cases" ] || usage "no case directory '$cases'"; cases=$(cd "$cases" && pwd) ;;
esac
kind=$(basename "$cases")
x=""; other="// os: windows"
case "$(uname -s)" in (MINGW*|MSYS*|CYGWIN*) x=.exe; other="// os: unix" ;; esac
out="$root/tmp/nightly-modes"
# one run at a time: each run starts by removing tmp/nightly-modes/, so a second one would delete the first's work under it.
# The lock holds the owner's pid; one whose owner is gone is taken over.
lock="$root/tmp/nightly-modes.lock"
mkdir -p "$root/tmp" || exit 2
if ! mkdir "$lock" 2>/dev/null; then
  owner=$(cat "$lock/pid" 2>/dev/null)
  if [ -n "$owner" ] && kill -0 "$owner" 2>/dev/null; then
    echo "nightly-modes.sh: another run (pid $owner) holds $lock; wait for it or remove the lock if it is stale" >&2; exit 2
  fi
  rm -rf "$lock"; mkdir "$lock" || exit 2
fi
echo $$ > "$lock/pid"
trap 'rm -rf "$lock"' EXIT
trap 'exit 130' INT TERM
rm -rf "$out"; mkdir -p "$out/result" || exit 2
if [ -n "$x" ]; then
  cat > "$out/win-run.ps1" <<'WINPS1'
$ErrorActionPreference = 'Stop'
$bin = [string]$args[0]
$wd = [string]$args[1]
$codeFile = [string]$args[2]
$markFile = [string]$args[3]
$what = [string]$args[4]
$secs = [int]$args[5]
[string[]]$rest = if ($args.Count -gt 6) { @($args[6..($args.Count - 1)] | ForEach-Object { [string]$_ }) } else { @() }

function Quote-Arg([string]$a) {
    if ($null -eq $a -or $a.Length -eq 0) { return '""' }
    if ($a -notmatch '[\s"]') { return $a }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append('"')
    $slashes = 0
    for ($i = 0; $i -lt $a.Length; $i++) {
        $ch = $a[$i]
        if ($ch -eq '\') {
            $slashes++
        } elseif ($ch -eq '"') {
            [void]$sb.Append('\', $slashes * 2 + 1)
            [void]$sb.Append('"')
            $slashes = 0
        } else {
            if ($slashes -gt 0) { [void]$sb.Append('\', $slashes); $slashes = 0 }
            [void]$sb.Append($ch)
        }
    }
    if ($slashes -gt 0) { [void]$sb.Append('\', $slashes * 2) }
    [void]$sb.Append('"')
    return $sb.ToString()
}

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $bin
$psi.WorkingDirectory = $wd
$psi.UseShellExecute = $false
if ($rest.Count -gt 0) {
    $psi.Arguments = ($rest | ForEach-Object { Quote-Arg $_ }) -join ' '
}

$p = New-Object System.Diagnostics.Process
$p.StartInfo = $psi
if (-not $p.Start()) {
    [System.IO.File]::WriteAllText($codeFile, "127`n")
    exit 0
}

$ms = [int][Math]::Min([long]$secs * 1000L, [long][int]::MaxValue)
if (-not $p.WaitForExit($ms)) {
    try {
        $tk = New-Object System.Diagnostics.ProcessStartInfo
        $tk.FileName = 'taskkill.exe'
        $tk.Arguments = "/T /F /PID $($p.Id)"
        $tk.UseShellExecute = $false
        $tk.RedirectStandardOutput = $true
        $tk.RedirectStandardError = $true
        $kp = [System.Diagnostics.Process]::Start($tk)
        if ($kp) { [void]$kp.WaitForExit(5000); $kp.Dispose() }
    } catch {}
    try { if (-not $p.HasExited) { $p.Kill() } } catch {}
    try { [void]$p.WaitForExit(5000) } catch {}
    [System.IO.File]::WriteAllText($markFile, "$what timed out after $secs s`n")
    [System.IO.File]::WriteAllText($codeFile, "137`n")
    $p.Dispose()
    exit 0
}
$ec = $p.ExitCode
$p.Dispose()
[System.IO.File]::WriteAllText($codeFile, "$ec`n")
exit 0
WINPS1
fi
# the time limits in seconds: a program run (120 s scaled, rounded up; TestTime.cs: 1 when unset or not positive), a driver run
run_s=$(awk -v f="${BAYAN_TEST_TIME_SCALE:-1}" 'BEGIN { f += 0; if (f <= 0) f = 1; s = 120 * f; c = int(s); if (c < s) c++; print c }')
case ${BAYAN_CC_TIMEOUT_S:-} in (''|*[!0-9]*|0) driver_s=600 ;; (*) driver_s=$BAYAN_CC_TIMEOUT_S ;; esac

# kills the process $1 and every process under it (a timed-out driver's cc or zig): stopped first, so it starts no new child
# while its children are read from ps (Git Bash's ps has no -o: the process alone is killed there)
killtree() {
  local c
  kill -STOP "$1" 2>/dev/null
  for c in $(ps -A -o pid= -o ppid= 2>/dev/null | awk -v p="$1" '$2 == p { print $1 }'); do killtree "$c"; done
  kill -KILL "$1" 2>/dev/null
}

# waits for the process $1, killed after $2 s (no GNU timeout on macOS): a watchdog polls each second and, at the limit,
# writes "$4 timed out after $2 s" to $3 and kills it with its children; returns its status
watch() {
  local pid=$1 s=$2 mark=$3 what=$4 w code
  ( i=0
    while [ $i -lt "$s" ]; do sleep 1; kill -0 "$pid" 2>/dev/null || exit 0; i=$((i + 1)); done
    echo "$what timed out after $s s" > "$mark"; killtree "$pid" ) > /dev/null 2>&1 &
  w=$!
  wait "$pid"; code=$?
  kill "$w" 2>/dev/null; wait "$w" 2>/dev/null
  return $code
}

# stdin to stdout with each CRLF as LF, a lone CR kept (the C# compare dropped only "\r\n")
lf() { LC_ALL=C sed $'s/\r$//'; }

# runs $1 in the fresh work directory $2 with BAYAN_MUTANT $3 and BAYAN_COVERAGE $4 (`-` unset), the stdin file $5, the
# argument file $6 and the environment file $7 (each skipped when "" or absent), then the arguments after them; leaves $2.o,
# $2.e (CRLF as LF) and $2.c, and $2.timeout when it was killed at run_s. The environment file is golden.byn goldenRunEnv's:
# a `NAME=value` line sets NAME, a bare `NAME` line unsets it (run/memory-limit-exceeded sets BAYAN_MAX_MEMORY). Before it,
# a non-empty run_mem sets BAYAN_MAX_MEMORY (`-` unsets it), as goldenRunEnv does for run/ programs
run() {
  local bin=$1 work=$2 mut=$3 cov=$4 stdin=$5 argf=$6 envf=$7 l code; shift 7
  local a=("$@")
  rm -rf "$work"; mkdir -p "$work"
  if [ -n "$argf" ] && [ -f "$argf" ]; then
    while IFS= read -r l || [ -n "$l" ]; do a+=("${l%$'\r'}"); done < "$argf"
  fi
  [ -n "$stdin" ] && [ -f "$stdin" ] || stdin=/dev/null
  local win_wait=0 wbin wwork wcode wmark wps
  if [ -n "$x" ] && [ "$(LC_ALL=C head -c 2 "$bin" 2>/dev/null | tr -d '\0')" != '#!' ]; then
    win_wait=1
    wbin=$(cygpath -w "$bin" 2>/dev/null || printf '%s' "$bin")
    wwork=$(cygpath -w "$work" 2>/dev/null || printf '%s' "$work")
    wcode=$(cygpath -w "$work.rawcode" 2>/dev/null || printf '%s' "$work.rawcode")
    wmark=$(cygpath -w "$work.timeout" 2>/dev/null || printf '%s' "$work.timeout")
    wps=$(cygpath -w "$out/win-run.ps1" 2>/dev/null || printf '%s' "$out/win-run.ps1")
    rm -f "$work.rawcode"
  fi
  # a fixed run id: a test binary prints its Test.tempDir path (tmp/test-<runid>-<n>), so the plain and instrumented runs agree
  ( unset BAYAN_MUTANT BAYAN_COVERAGE; export BAYAN_TEST_RUN_ID=1
    case ${run_mem:-} in ('') ;; (-) unset BAYAN_MAX_MEMORY ;; (*) export BAYAN_MAX_MEMORY="$run_mem" ;; esac
    if [ -n "$envf" ] && [ -f "$envf" ]; then
      while IFS= read -r l || [ -n "$l" ]; do
        l=${l%$'\r'}
        case $l in ('') ;; (*=*) export "${l%%=*}=${l#*=}" ;; (*) unset "$l" ;; esac
      done < "$envf"
    fi
    [ "$mut" = - ] || export BAYAN_MUTANT="$mut"
    [ "$cov" = - ] || export BAYAN_COVERAGE="$cov"
    cd "$work" || exit 127
    if [ "$win_wait" = 1 ]; then
      exec powershell.exe -NoProfile -NonInteractive -InputFormat None -ExecutionPolicy Bypass -File "$wps" \
        "$wbin" "$wwork" "$wcode" "$wmark" "$(basename "$bin")" "$run_s" ${a[@]+"${a[@]}"} < "$stdin" > "$work.out" 2> "$work.err"
    fi
    exec "$bin" ${a[@]+"${a[@]}"} < "$stdin" > "$work.out" 2> "$work.err" ) &
  if [ "$win_wait" = 1 ]; then
    watch $! "$((run_s + 30))" "$work.timeout" "$(basename "$bin")"; code=$?
    [ ! -s "$work.rawcode" ] || code=$(tr -d '\r\n' < "$work.rawcode")
  else
    watch $! "$run_s" "$work.timeout" "$(basename "$bin")"; code=$?
  fi
  # PanicExit.Portable: the Windows fail-fast status is the 134 of an abort
  case $code in (3221226505|-1073740791) code=134 ;; esac
  lf < "$work.out" > "$work.o"; lf < "$work.err" > "$work.e"; echo "$code" > "$work.c"
}

# the driver with `$@` in the directory $1, BAYAN_MUTANT and BAYAN_COVERAGE unset; stdout to $2.out, stderr to $2.err, and
# $2.timeout when it was killed at driver_s
driver() {
  local dir=$1 log=$2; shift 2
  ( unset BAYAN_MUTANT BAYAN_COVERAGE; cd "$dir" && exec "$exe" "$@" > "$log.out" 2> "$log.err" ) &
  watch $! "$driver_s" "$log.timeout" "the driver's \`$1\`"
}

# the first line of a driver log $1 (.out then .err), for a failure message
said() { cat "$1.out" "$1.err" 2>/dev/null | grep -v '^[[:space:]]*$' | head -1 | cut -c1-200; }

mode_of() { local m; m=$(head -1 "$1" | tr -d '\r'); m=${m#// mode: }; case $m in (debug|fast) echo "$m" ;; (*) echo safe ;; esac; }

# the one-module package $1 holding the test case $2, built by `test --mode $3` and the flags after it; its log is $1.log
package() {
  local p=$1 src=$2 m=$3; shift 3
  mkdir -p "$p/src/app" && cp "$src" "$p/src/app/" && printf 'Package { name: "local/nm", version: "0.1.0" }\n' > "$p/package.byn"
  driver "$p" "$p.log" test --mode "$m" "$@"
}

# the file $3 under out/$2/<host>/ of the package $1
built() { local f; for f in "$1"/out/"$2"/*/"$3"; do [ -f "$f" ] && { echo "$f"; return 0; }; done; return 1; }

# each test of the plain binary $2 against the binary $3 under each `MUT,COV` of $4..; prints the first difference
tests_differ() {
  local d=$1 plain=$2 other=$3 n=$4 v i; shift 4
  for ((i = 0; i < n; i++)); do
    run "$plain" "$d/w" - - "" "" "" --test "$i"
    for v in "$@"; do
      rm -f "$d/counters/cov".*
      run "$other" "$d/v" "${v%%,*}" "${v#*,}" "" "" "" --test "$i"
      if ! cmp -s "$d/w.o" "$d/v.o"; then echo "test $i, $(label "$v"): stdout differs from the plain test binary"; return 0; fi
      if ! cmp -s "$d/w.e" "$d/v.e"; then echo "test $i, $(label "$v"): stderr differs from the plain test binary"; return 0; fi
      if ! cmp -s "$d/w.c" "$d/v.c"; then
        echo "test $i, $(label "$v"): exit code $(cat "$d/v.c"), the plain test binary's $(cat "$d/w.c")"; return 0
      fi
    done
  done
}
label() {
  case $1 in
    (-,-) echo "BAYAN_MUTANT unset, BAYAN_COVERAGE unset" ;;
    (*,-) echo "BAYAN_MUTANT=${1%%,*}" ;;
    (*) echo "BAYAN_COVERAGE set" ;;
  esac
}

# the test binary half of mutate and coverage for the test case $2 in the scratch directory $1: the failure, or nothing
test_binary() {
  local d=$1 src=$2 mode=$3 m plain other n
  m=$(mode_of "$src")
  package "$d/plain" "$src" "$m"
  plain=$(built "$d/plain" "$m" "nm-test$x") || { echo "the plain test binary did not build: $(said "$d/plain.log")"; return; }
  n=$(sed -n '1s/^running \([0-9][0-9]*\) .*/\1/p' "$d/plain.log.out")
  [ "${n:-0}" -gt 0 ] || { echo "no tests: $(said "$d/plain.log")"; return; }
  mkdir -p "$d/counters"
  if [ "$mode" = mutate ]; then
    package "$d/mutate" "$src" "$m" --mutate --run true
    other=$(built "$d/mutate" "$m" "nm-mutate$x") || { echo "the --mutate test binary did not build: $(said "$d/mutate.log")"; return; }
    tests_differ "$d" "$plain" "$other" "$n" -,- 0,- x1,-
  else
    package "$d/coverage" "$src" "$m" --coverage
    other=$(built "$d/coverage" "$m" "nm-test$x") || { echo "the --coverage test binary did not build: $(said "$d/coverage.log")"; return; }
    tests_differ "$d" "$plain" "$other" "$n" -,- "-,$d/counters/cov"
  fi
}

# the program file the driver builds for the case $3 at $2: a `<dir>/main.byn` in place, else a copy alone in $1/src/<kind>/
program() {
  if [ "$(basename "$2")" = main.byn ] && [ "$3" != main.byn ]; then echo "$2"; return 0; fi
  mkdir -p "$1/src/$kind" && cp "$2" "$1/src/$kind/" && echo "$1/src/$kind/$(basename "$2")"
}

# the directory of the program file $1 when it is a `<dir>/main.byn` case with a package.byn, which it is built as (`--package`), as
# golden.byn `goldenBuildArgs` builds it (`Rt.Internal.*` needs the compiler's package name: run/rt-internal-run-group); else nothing
package_dir() { case $1 in ("$cases"/*/main.byn) [ ! -f "$(dirname "$1")/package.byn" ] || dirname "$1" ;; esac; }

# the program half of mutate or coverage ($4) for the case $2 in the scratch directory $1: the failure, or nothing. mutate runs the
# `--schemata-files` build with BAYAN_MUTANT unset, `0` and `x1`; coverage the `--coverage` build with BAYAN_COVERAGE unset and
# set, which must write a counter file
program_case() {
  local d=$1 src=$2 name=$3 mode=$4 m files v base want got s at p
  local flags=(--coverage) runs=(- "$d/counters/cov")
  m=$(mode_of "$src")
  src=$(program "$d" "$src" "$name") || { echo "cannot copy to $d/src"; return; }
  if [ "$mode" = mutate ]; then
    if [ -n "$x" ]; then
      files=$(find "$(dirname "$src")" -name '*.byn' | LC_ALL=C sort | cygpath -m -f - | paste -sd, -)
    else
      files=$(find "$(dirname "$src")" -name '*.byn' | LC_ALL=C sort | paste -sd, -)
    fi
    flags=(--schemata-files "$files"); runs=(- 0 x1)
  fi
  p=$(package_dir "$src")
  # as golden.byn goldenRunEnv (plan 036): the program runs under BAYAN_MAX_MEMORY=2G, or none when its package.byn sets
  # memoryLimit; run() reads run_mem (`-` unsets), then the case's .env
  local run_mem=2G
  if [ -n "$p" ] && grep -q 'memoryLimit' "$p/package.byn"; then run_mem=-; fi
  if ! driver "$root" "$d/build" build --mode "$m" ${p:+--package "$p"} "${flags[@]}" -o "$d/prog$x" "$src"; then
    echo "the $([ "$mode" = mutate ] && echo schemata || echo coverage) build failed: $(said "$d/build")"; return
  fi
  base="$cases/${name%.byn}"
  mkdir -p "$d/counters"
  for v in "${runs[@]}"; do
    if [ "$mode" = mutate ]; then
      at="BAYAN_MUTANT=${v/-/unset}"; run "$d/prog$x" "$d/w" "$v" - "$base.stdin" "$base.args" "$base.env"
    else
      at="BAYAN_COVERAGE $([ "$v" = - ] && echo unset || echo set)"; run "$d/prog$x" "$d/w" - "$v" "$base.stdin" "$base.args" "$base.env"
    fi
    for s in stdout:o stderr:e; do
      if [ -f "$base.${s%:*}" ]; then lf < "$base.${s%:*}" > "$d/want"; else : > "$d/want"; fi
      cmp -s "$d/want" "$d/w.${s#*:}" || { echo "$at: ${s%:*} differs from $kind/${name%.byn}.${s%:*}"; return; }
    done
    want=""; [ ! -f "$base.exitcode" ] || want=$(tr -d ' \t\r\n' < "$base.exitcode")
    [ "$want" != 0 ] || want=""
    got=$(cat "$d/w.c"); [ "$got" != 0 ] || got=""
    [ "$want" = "$got" ] || { echo "$at: exit code '${got}', $kind/${name%.byn}.exitcode says '${want}'"; return; }
  done
  # a panic writes them too (bayan-rt.c `byn_cov_flush`); a case that expects 137 is SIGKILLed (run/io-stdin-flush,
  # run/io-stdin-bytes-flush) and one that expects 143 ends by an unclaimed SIGTERM (run/process-cleanup-sigterm,
  # run/signals-drop-restores), so nothing can write them
  if [ "$mode" = coverage ] && [ "$want" != 137 ] && [ "$want" != 143 ] && ! ls "$d/counters" | grep '^cov\.' >/dev/null; then
    echo "BAYAN_COVERAGE set: no counter file cov.<pid>"
  fi
}

# ownership for the case $2 in the scratch directory $1: the failure, or nothing
ownership() {
  local d=$1 src=$2 m c p
  if [ "${src%.test.byn}" = "$src" ]; then src=$(program "$d" "$src" "$3") || { echo "cannot copy to $d/src"; return; }; fi
  p=$(package_dir "$src")
  for m in safe fast; do
    if [ "${src%.test.byn}" != "$src" ]; then
      package "$d/$m" "$src" "$m"
      c=$(built "$d/$m" "$m" c/main.c) || { echo "--mode $m: \`test\` left no C: $(said "$d/$m.log")"; return; }
    else
      c="$d/$m.c"
      if ! driver "$root" "$d/$m" build --emit-c --mode "$m" ${p:+--package "$p"} "$src"; then
        echo "--mode $m: build --emit-c failed: $(said "$d/$m")"; return
      fi
      cp "$d/$m.out" "$c"
    fi
    if grep -q byn_own_ "$c"; then echo "--mode $m: the C holds byn_own"; return; fi
  done
}

# libc for the case $2 in the scratch directory $1: its units go to $1/c/, then the failure, or nothing
libc() {
  local d=$1 src=$2 m c r
  mkdir -p "$d/c"
  if [ "${src%.test.byn}" != "$src" ]; then
    package "$d/test" "$src" safe
    c=$(built "$d/test" safe c/main.c) || { echo "\`test\` left no C: $(said "$d/test.log")"; return; }
    cp "$c" "$d/c/test.c"
  else
    src=$(program "$d" "$src" "$3") || { echo "cannot copy to $d/src"; return; }
    for m in debug safe fast; do
      if ! driver "$root" "$d/$m" build --emit-c --mode "$m" "$src"; then echo "--mode $m: build --emit-c failed: $(said "$d/$m")"; return; fi
      cp "$d/$m.out" "$d/c/$m.c"
    done
  fi
  r=$(bash "$root/scripts/ci/libc-inventory-check.sh" --emitted "$d/c" "$root" 2>&1 | sed 's/^libc-inventory-check: //' \
    | grep -v -e '^ok$' -e '^listed in 011-c-inventory.md but no emitted unit calls it: ' | paste -sd ';' - | sed 's/;/; /g')
  [ -z "$r" ] || echo "$r"
}

# the cases: the top-level *.byn, then each <dir>/main.byn, in ordinal order
names=""; [ " ${modes[*]} " = " bound " ] || names=$( (cd "$cases" && { ls | grep '\.byn$' | while IFS= read -r f; do [ -f "$f" ] && echo "$f"; done
  for f in */main.byn; do [ -f "$f" ] && echo "$f"; done; }) | LC_ALL=C sort)

# the units, `<mode> <name>`; cases a mode leaves out are counted in left_<mode>
: > "$out/units"
for mode in "${modes[@]}"; do
  [ "$mode" != bound ] || continue
  taken=0; left=0
  while IFS= read -r name; do
    [ -n "$name" ] || continue
    case $name in (*"$only"*) ;; (*) continue ;; esac
    case $mode/$name in (libc/*/*) left=$((left + 1)); continue ;; esac
    [ "$limit" = 0 ] || [ "$taken" -lt "$limit" ] || continue
    taken=$((taken + 1)); echo "$mode $name" >> "$out/units"
  done <<EOF
$names
EOF
  eval "left_$mode=$left"
done

# worker $1 of $jobs: the units whose index is $1 modulo $jobs; result/<index> holds `ok`, `skip` or `fail <message>`
worker() {
  local k=$1 i=0 mode name d src r t
  while IFS=' ' read -r mode name; do
    if [ $((i % jobs)) = "$k" ]; then
      src="$cases/$name"; d="$out/$mode/$(echo "${name%.byn}" | tr / _)"; mkdir -p "$d"
      if [ "$mode" = ownership ]; then r=$(ownership "$d" "$src" "$name")
      elif [ "$mode" = libc ]; then r=$(libc "$d" "$src" "$name")
      elif [ "${name%.test.byn}" != "$name" ]; then r=$(test_binary "$d" "$src" "$mode")
      elif head -2 "$src" | tr -d '\r' | grep -xF "$other" >/dev/null; then r=skip
      else r=$(program_case "$d" "$src" "$name" "$mode")
      fi
      # a run killed at its time limit fails the case, whatever its output compared as
      t=$(find "$d" -name '*.timeout' -exec cat {} + 2>/dev/null | head -1); [ -z "$t" ] || r=$t
      case $r in ('') echo ok ;; (skip) echo skip ;; (*) echo "fail $r" ;; esac > "$out/result/$i"
    fi
    i=$((i + 1))
  done < "$out/units"
}
# live progress. The units file is ordered by mode, so a mode's units are the index range [ustart_<m>, ustart_<m> + ucount_<m>).
every=${NIGHTLY_MODES_EVERY:-25}; beat=${NIGHTLY_MODES_HEARTBEAT_S:-60}; poll_s=${NIGHTLY_MODES_POLL_S:-2}
t_run=$(date +%s); mkdir -p "$out/seen"
cmodes=(); idx=0
for mode in "${modes[@]}"; do
  [ "$mode" != bound ] || continue
  cmodes+=("$mode"); n=$(grep -c "^$mode " "$out/units" || true)
  eval "ustart_$mode=$idx ucount_$mode=$n udone_$mode=0 ufail_$mode=0 ustate_$mode=0 ulastn_$mode=0 ulastt_$mode=0 ut0_$mode=0"
  idx=$((idx + n))
done
# poll: announce the starts, the new failures, the progress and the ends of the case modes
poll() {
  local m s n c f st i r now prev=1
  now=$(date +%s)
  for m in ${cmodes[@]+"${cmodes[@]}"}; do
    eval "s=\$ustart_$m n=\$ucount_$m c=\$udone_$m f=\$ufail_$m st=\$ustate_$m"
    [ "$st" != 2 ] || continue
    [ "$prev" = 1 ] || break       # a mode starts when the one before it is done
    if [ "$st" = 0 ]; then
      echo "nightly-modes: $m start, $n cases"; st=1; eval "ustate_$m=1 ut0_$m=$now ulastt_$m=$now"
    fi
    i=$s
    while [ "$i" -lt $((s + n)) ]; do
      if [ ! -e "$out/seen/$i" ] && [ -s "$out/result/$i" ]; then
        r=$(cat "$out/result/$i"); : > "$out/seen/$i"; c=$((c + 1))
        case $r in (fail*) f=$((f + 1)); r=${r#fail }
          echo "nightly-modes: FAIL $m $kind/$(sed -n "$((i + 1))p" "$out/units" | cut -d' ' -f2-): $(printf '%s\n' "$r" | head -1)" ;; esac
      fi
      i=$((i + 1))
    done
    eval "udone_$m=$c ufail_$m=$f"
    eval "ln=\$ulastn_$m lt=\$ulastt_$m t0=\$ut0_$m"
    if [ "$c" -ge "$n" ]; then
      echo "nightly-modes: $m finished, $c/$n done, $f failed, in $((now - t0))s"; eval "ustate_$m=2"
    else
      prev=0
      if [ $((c - ln)) -ge "$every" ] || [ $((now - lt)) -ge "$beat" ]; then
        echo "nightly-modes: $m $c/$n done, $f failed, elapsed $((now - t0))s"; eval "ulastn_$m=$c ulastt_$m=$now"
      fi
    fi
  done
}
# tree_rss PID: the resident KB of PID and its descendants
tree_rss() { ps -A -o pid= -o ppid= -o rss= 2>/dev/null | awk -v r="$1" '{ p[$1] = $2; m[$1] = $3 } END { for (q in p) { x = q; while (x != "" && x != 0 && x != r) x = p[x]; if (x == r) s += m[q] } print s + 0 }'; }

pids=()
k=0; while [ $k -lt "$jobs" ]; do worker $k & pids+=($!); k=$((k + 1)); done
while :; do
  alive=0; for p in ${pids[@]+"${pids[@]}"}; do ! kill -0 "$p" 2>/dev/null || alive=1; done
  poll
  [ $alive = 1 ] || break
  sleep "$poll_s"
done
wait

# bound: the block passed when the driver exited 0 and reported 1 passed and nothing pending; result/bound holds `ok` or `fail <message>`
title='a run over tests/cases keeps the runner and each worker under 15 MB and leaves no scratch directory'
case " ${modes[*]} " in
  (*" bound "*)
    echo "nightly-modes: bound start, 1 cases"
    tb=$(date +%s)
    ( unset BAYAN_GOLDEN_BOUND_SHARD BAYAN_TEST_SHARD BAYAN_MUTANT BAYAN_COVERAGE
      cd "$root" && BAYAN_TEST_TIMEOUT_MS=18000000 exec "$exe" test --package src src/driver --only "$title" > "$out/bound.log" 2>&1 ) &
    bpid=$!; tick=0
    while kill -0 "$bpid" 2>/dev/null; do
      sleep 1; tick=$((tick + 1))
      if [ "$tick" -ge "$beat" ]; then
        tick=0
        echo "nightly-modes: bound 0/1 done, 0 failed, elapsed $(( $(date +%s) - tb ))s, rss $(( $(tree_rss "$bpid") / 1024 )) MB, last: $(grep -v '^[[:space:]]*$' "$out/bound.log" 2>/dev/null | tail -1 | cut -c1-120)"
      fi
    done
    code=0; wait "$bpid" || code=$?
    if grep -qF '(pending)' "$out/bound.log"; then r="fail the block reported pending"
    elif [ "$code" != 0 ] || ! grep -qE '(^|[^0-9])1 passed' "$out/bound.log"; then
      r="fail exit $code: $(grep -v '│' "$out/bound.log" | grep -v '^[[:space:]]*$' | tail -6 | paste -sd ';' - | cut -c1-400)"
    else r=ok
    fi
    echo "$r" > "$out/result/bound"
    grep -E '^ *(full tree|shard [0-9]+/[0-9]+): runner ' "$out/bound.log" | sed 's/^ */nightly-modes: bound: /'
    if [ "$r" = ok ]; then echo "nightly-modes: bound finished, 1/1 done, 0 failed, in $(( $(date +%s) - tb ))s"
    else echo "nightly-modes: bound finished, 0/1 done, 1 failed, in $(( $(date +%s) - tb ))s"; fi ;;
esac

summary=""; failed=0; i=0
for mode in "${modes[@]}"; do eval "ok_$mode=0 fail_$mode=0 skip_$mode=0"; done
while IFS=' ' read -r mode name; do
  r=$(cat "$out/result/$i" 2>/dev/null || echo "fail no result")
  case $r in
    (ok) eval "ok_$mode=\$((ok_$mode + 1))" ;;
    (skip) eval "skip_$mode=\$((skip_$mode + 1))" ;;
    (*) [ -e "$out/seen/$i" ] || echo "nightly-modes: FAIL $mode $kind/$name: ${r#fail }"; eval "fail_$mode=\$((fail_$mode + 1))"; failed=1 ;;
  esac
  i=$((i + 1))
done < "$out/units"
# libc corpus: the direct library calls of every unit together are the listed ones, no fewer (a full run alone)
if [ -z "$only" ] && [ "$limit" = 0 ] && grep -q '^libc ' "$out/units"; then
  mkdir -p "$out/libc-all"
  for c in "$out"/libc/*/c/*.c; do [ -f "$c" ] && cp "$c" "$out/libc-all/$(basename "$(dirname "$(dirname "$c")")")-$(basename "$c")"; done
  r=$(bash "$root/scripts/ci/libc-inventory-check.sh" --emitted "$out/libc-all" "$root" 2>&1 \
    | sed -n 's/^libc-inventory-check: \(listed in 011-c-inventory.md but no emitted unit calls it: .*\)/\1/p' | paste -sd ';' - | sed 's/;/; /g')
  [ -z "$r" ] || { echo "nightly-modes: FAIL libc corpus: $r"; failed=1; }
fi
for mode in "${modes[@]}"; do
  if [ "$mode" = bound ]; then
    r=$(cat "$out/result/bound")
    if [ "$r" = ok ]; then part="bound passed"; else echo "nightly-modes: FAIL bound: ${r#fail }"; part="bound failed"; failed=1; fi
    summary="${summary:+$summary; }$part"; continue
  fi
  eval "o=\$ok_$mode f=\$fail_$mode s=\$skip_$mode l=\$left_$mode"
  part="$mode $o ok, $f failed, $s skipped (os)"
  [ "$mode" != libc ] || part="$part, $l left out (<dir>/main.byn: not in the C# selection)"
  summary="${summary:+$summary; }$part"
done
echo "nightly-modes: $summary"
exit $failed

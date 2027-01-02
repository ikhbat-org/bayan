#!/usr/bin/env bash
# The full suite with no dotnet call (spec 019 R15, T23): golden cases, Bayān tests, CLI parity cases, script tests,
# runtime C tests.
#   bash scripts/test.sh [--jobs N] [--only <part>[,<part>...]] [--skip <part>]... [--shard i/n] [--golden-case <text>]... [--coverage] [--no-slow] [--parallel-parts] [--golden-opt debug|safe|fast]
# Parts, in order:
#   golden   $BAYAN_EXE test tests/cases --jobs N (the self-hosted golden runner, src/driver/golden.byn)
#   bayan    $BAYAN_EXE test --package src src/<m> for each src/<m> with a test block, then test lib/std/<m> for each module, and tools/fuzz/region-gen.byn
#   parity   scripts/parity/run.sh <tool> --impl $BAYAN_EXE for each tests/parity/cli-<tool> (spec 019 T25); skipped on Windows
#   scripts  scripts/ci/script-tests.sh: unix on macOS and Linux; SCRIPT_TESTS_GROUPS replaces the groups
#            (ci.yml: `fast` or `fast docs` in the other-parts job, `slow` in the slow job), less the docs group (its own
#            part, except under `--only scripts` or with `quick`, where the scripts part keeps it and never reuses a cached pass) and the repo tests (`no-repo`); skipped on Windows, and with no group left
#   repo     scripts/ci/script-tests.sh with the same groups, only the tests that read the checkout's own .git (`only-repo`;
#            spec 020 T13c): a `never` row of scripts/selfhost/result-cache.tsv, so it is never cached; skipped on Windows
#   runtime  runtime/tests/run.sh; skipped with no C compiler (no $CC, cc or zig)
#   docs     scripts/ci/script-tests.sh docs, when the groups hold `docs` (on Linux by default; spec 020 T13b): a `never` row of
#            scripts/selfhost/result-cache.tsv, so it runs on every cache-on run (it reads the checkout's .git); skipped on
#            Windows and where the groups lack it
# --jobs (default: the CPU count) bounds parallel work in golden, bayan, parity, and script-tests.sh (SCRIPT_TESTS_JOBS).
# --skip <part> (repeatable) leaves that part out, as --only leaves out the others (ci.yml: `--skip golden` beside the golden shards).
# --shard i/n (1 <= i <= n <= 64): the golden part runs shard i of n (BAYAN_TEST_SHARD, src/driver/golden.byn goldenShard; spec 019
# T30, R17). The variable is set for the golden part only; one from the caller is dropped, since the bayan part's test blocks start the
# runner.
# --golden-case <text> (repeatable): the golden part runs only the cases whose <kind>/<case> name contains one of the texts (the
# runner's --only; ci.yml's macOS shard of a PR into dev). Refused with the result cache, whose key does not hold it.
# --coverage: the bayan part runs the src/ packages through scripts/quality/coverage.sh (`test --coverage`, then the
# ratchet against tests/quality-baseline.json, spec 019 R16, T29; report in tmp/quality/bayan-quality.json); the other
# parts have no coverage build and run as without it.
# BAYAN_EXE: the self-hosted driver; unset, src/driver is built with the pinned bayan (scripts/pinned-bayan.sh) into the
# run's log directory, or copied from tmp/stage1-cache (scripts/stage1-cache.sh: keyed by the trees of src, bootstrap, lib and
# runtime, the pinned path and the C compiler the pinned build uses; a dirty one of those directories builds anew; PINNED_BAYAN, for tests, always builds). Each part's output is in <root>/tmp/test.XXXXXX/<part>.log and its row in units.tsv beside it
# (spec 020 T3: <part>\t<outcome>\t<tests>\t<seconds>, one row per part, a `skip` row for a part --only excludes or --skip
# leaves out), both removed when every part passes. One summary line per part; exit 1 when any part fails, 2 on a usage error
# or when golden, bayan or parity would run unstubbed with no zig on PATH (TEST_SH_NO_ZIG=1 runs anyway).
# BAYAN_RESULT_CACHE=off|on|record (spec 020 T9, R25; default off, anything else is a usage error): off prints `result cache: off`
# and nothing else changes. on and record compute the one whole-suite key once (`key` of tools/selfhost/result-cache.byn, run by
# $BAYAN_EXE); a host where it cannot be computed prints the tool's `result cache: key unavailable: ...` line and runs every part
# as off does, recording nothing (R12). With the key, every part that runs gets only the allow-listed variables (the `env`,
# `env-file` and `env-out` rows of scripts/selfhost/result-cache.tsv, R4; HOME is one of them) and a new empty BAYAN_CACHE in the log
# directory (R6), and `store` is handed its units.tsv row. on also calls `lookup` once per asked part before any runs: a hit is
# reported from its entry and not started, except the sample (R16, Q1291 (b): each hit whose sha256 of HEAD's commit + part falls in the first 5% of the range; a run may rerun none), which reruns, and fails the run with a
# SOUNDNESS: line when it does not pass; barred parts and misses run. record never calls `lookup`. The cache never picks parts:
# --only and --skip choose them as before (R14). The report lines (R24) close the part summary. A reused part's units.tsv row is
# `skip`, since it did not run.
# Tests only: TEST_SH_GOLDEN, TEST_SH_BAYAN, TEST_SH_PARITY, TEST_SH_SCRIPTS, TEST_SH_REPO, TEST_SH_RUNTIME, TEST_SH_DOCS replace a part's command (golden's gets
# `--jobs N`), and no driver is built for a replaced part; TEST_SH_RESULT_CACHE replaces `$BAYAN_EXE run
# tools/selfhost/result-cache.byn --`; TEST_SH_ZIG replaces the command name the zig preflight looks for. bash 3.2.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root" || exit 2

jobs=""; only=""; only_list=""; skips=""; shard=""; golden_cases=""; coverage=0
noslow=${BAYAN_SKIP_SLOW:-0}
parallel_parts=${BAYAN_PARALLEL_PARTS:-0}
golden_opt=${BAYAN_GOLDEN_OPT:-}
while [ $# -gt 0 ]; do
  case "$1" in
    (--jobs) [ $# -ge 2 ] || { echo "test.sh: --jobs expects a number" >&2; exit 2; }; jobs=$2; shift 2 ;;
    (--only) [ $# -ge 2 ] || { echo "test.sh: --only expects a part" >&2; exit 2; }; only=$2; shift 2 ;;
    (--skip) [ $# -ge 2 ] || { echo "test.sh: --skip expects a part" >&2; exit 2; }
      case "$2" in (golden|bayan|parity|scripts|repo|runtime|docs) ;; (*) echo "test.sh: unknown part '$2' (golden, bayan, parity, scripts, repo, runtime, docs)" >&2; exit 2 ;; esac
      skips="$skips $2"; shift 2 ;;
    (--shard) [ $# -ge 2 ] || { echo "test.sh: --shard expects i/n" >&2; exit 2; }; shard=$2; shift 2 ;;
    (--golden-case) [ $# -ge 2 ] || { echo "test.sh: --golden-case expects a text" >&2; exit 2; }; golden_cases="$golden_cases --only $2"; shift 2 ;;
    (--coverage) coverage=1; shift ;;
    (--no-slow) noslow=1; shift ;;
    (--parallel-parts) parallel_parts=1; shift ;;
    (--golden-opt) [ $# -ge 2 ] || { echo "test.sh: --golden-opt expects debug, safe or fast" >&2; exit 2; }; golden_opt=$2; shift 2 ;;
    (*) echo "test.sh: unexpected argument '$1' (--jobs N, --only <part>[,<part>...], --skip <part>, --shard i/n, --golden-case <text>, --coverage, --no-slow, --parallel-parts, --golden-opt debug|safe|fast)" >&2; exit 2 ;;
  esac
done
if [ -n "$only" ]; then
  only_list=" "
  _old_ifs=$IFS; IFS=','
  for _op in $only; do
    case "$_op" in
      (golden|bayan|parity|scripts|repo|runtime|docs) only_list="${only_list}${_op} " ;;
      (*) IFS=$_old_ifs; echo "test.sh: unknown part '$_op' (golden, bayan, parity, scripts, repo, runtime, docs)" >&2; exit 2 ;;
    esac
  done
  IFS=$_old_ifs
fi
case "$golden_opt" in (""|debug|safe|fast) ;; (*) echo "test.sh: --golden-opt must be debug, safe or fast, got '$golden_opt'" >&2; exit 2 ;; esac
# --shard as the runner reads BAYAN_TEST_SHARD: i/n, whole numbers with 1 <= i <= n <= 64.
unset BAYAN_TEST_SHARD
if [ -n "$shard" ]; then
  si=${shard%%/*}; sn=${shard#*/}; ok=1
  case "$shard" in (*/*) ;; (*) ok=0 ;; esac
  case "$si" in (""|*[!0-9]*|?????????*) ok=0 ;; esac
  case "$sn" in (""|*[!0-9]*|?????????*) ok=0 ;; esac
  [ $ok = 1 ] && [ $((10#$si)) -ge 1 ] && [ $((10#$si)) -le $((10#$sn)) ] && [ $((10#$sn)) -le 64 ] \
    || { echo "test.sh: --shard expects i/n, whole numbers with 1 <= i <= n <= 64, got '$shard'" >&2; exit 2; }
fi
if [ -z "$jobs" ]; then
  jobs=$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1)
fi
case "$jobs" in (""|*[!0-9]*|0) echo "test.sh: --jobs expects a positive whole number, got '$jobs'" >&2; exit 2 ;; esac
rcache=${BAYAN_RESULT_CACHE:-off}
case "$rcache" in (off|on|record) ;; (*) echo "test.sh: BAYAN_RESULT_CACHE must be off, on or record, got '$rcache'" >&2; exit 2 ;; esac
[ -z "$golden_cases" ] || [ "$rcache" = off ] || { echo "test.sh: --golden-case needs BAYAN_RESULT_CACHE=off, got '$rcache'" >&2; exit 2; }
os=unix; case "$(uname -s)" in (MINGW*|MSYS*|CYGWIN*) os=windows ;; (Linux) os=linux ;; esac

# zig preflight: the golden, bayan and parity parts hold cross-target, doctor and toolchain-cache cases that find zig on PATH
# (ci.yml installs it, scripts/ci/install-zig.sh). Without it those cases fail only at the end of a long run (2026-12-13 on wp1:
# 35 min, 55 golden + 5 bayan + 3 parity failures), so a run that starts one of these parts unstubbed stops here, exit 2.
# Parity never runs on Windows (see the parity part), so it does not count there. TEST_SH_NO_ZIG=1 runs without zig anyway.
zig_parts=""
for p in golden bayan parity; do
  case " $skips " in (*" $p "*) continue ;; esac
  if [ -n "$only_list" ]; then case "$only_list" in (*" $p "*) ;; (*) continue ;; esac; fi
  [ "$p" = parity ] && [ "$os" = windows ] && continue
  case "$p" in (golden) stub=${TEST_SH_GOLDEN:-} ;; (bayan) stub=${TEST_SH_BAYAN:-} ;; (parity) stub=${TEST_SH_PARITY:-} ;; esac
  [ -n "$stub" ] || zig_parts="$zig_parts $p"
done
if [ -n "$zig_parts" ] && [ "${TEST_SH_NO_ZIG:-}" != 1 ] && ! command -v "${TEST_SH_ZIG:-zig}" >/dev/null 2>&1; then
  echo "test.sh: zig is not on PATH; the parts$zig_parts have cases that need it. Put zig on PATH (scripts/ci/install-zig.sh) or set TEST_SH_NO_ZIG=1 to run without it" >&2
  exit 2
fi
# ... and it must be the pinned zig (.zig-version): another version fails cases late too (owner 2026-12-15: check the environment
# and fail fast). TEST_SH_ZIG_ANY=1 accepts any version.
if [ -n "$zig_parts" ] && [ "${TEST_SH_NO_ZIG:-}" != 1 ] && [ "${TEST_SH_ZIG_ANY:-}" != 1 ]; then
  ENV_CHECK_ZIG="${TEST_SH_ZIG:-zig}" bash "$root/scripts/hosts/env-check.sh" --zig >/dev/null \
    || { echo "test.sh: the parts$zig_parts need the pinned zig; set TEST_SH_ZIG_ANY=1 to run with another" >&2; exit 2; }
fi
mkdir -p "$root/tmp"
# Every part shares one zig cache unless the caller names one (scripts/ci/env.sh, which also trims it).
. "$root/scripts/ci/env.sh"
logs="$(mktemp -d "$root/tmp/test.XXXXXX")" || exit 2
failed=""

# summary <part> <status> <seconds> <detail>
summary() { printf 'test: %-8s %-4s %4ss  %s\n' "$1" "$2" "$3" "$4"; }

# unit_row <part> <outcome> <tests> <seconds>: one row of the run's structured per-part results (spec 020 T3) appended to
# units.tsv in the log directory, in part order. The outcome is pass|fail|skip: test.sh has no per-part time limit of its
# own and reads no child's signal, so a part that did not pass is always `fail` (the golden runner's own time-outs are
# cases inside its output, and a crash is a non-zero exit like any other).
unit_row() { printf '%s\t%s\t%s\t%s\n' "$1" "$2" "$3" "$4" >>"$logs/units.tsv"; }

# unit_tests <part> <log>: the count of tests that part ran, from that part's own output (R24's source of counts); 0 when it
# printed none of its count lines (a stub, a driver that never built).
unit_tests() {
  local name=$1 log=$2 n
  case "$name" in
    golden)  # one `passed|failed|skipped|timed out <kind>/<case>` line per case (src/driver/golden.byn goldenPrint)
      grep -cE '^(passed|failed|skipped|timed out) ' "$log" ;;
    bayan)   # each module run's summary line `<◆> P passed [· ✗ F failed] [· K pending] · <t>s` (src/driver/test.byn t11Summary)
      awk '/^[^ ]+ [0-9]+ passed( |$)/ {
             for (i = 2; i < NF; i++)
               if ($i ~ /^[0-9]+$/ && ($(i + 1) == "passed" || $(i + 1) == "failed" || $(i + 1) == "pending")) t += $i
           } END { print t + 0 }' "$log" ;;
    parity)  # `PASS <tool> <n> cases` per passing tool, one `FAIL <tool>/<case>` line per failing case (scripts/parity/run.sh)
      awk '/^PASS / && $NF == "cases" && $(NF - 1) ~ /^[0-9]+$/ { t += $(NF - 1) } /^FAIL / { t++ } END { print t + 0 }' "$log" ;;
    scripts|repo|docs) # `script-tests: N passed` (scripts/ci/script-tests.sh); a failing run prints no total, so its `== <file>` lines count
      n=$(sed -n 's/^script-tests: \([0-9][0-9]*\) passed (bash .*$/\1/p' "$log" | tail -n 1)
      if [ -n "$n" ]; then echo "$n"; else grep -c '^== [^ ][^ ]*$' "$log"; fi ;;
    runtime) # `<pass> ok, <fail> failed, <skipped> skipped` (runtime/tests/run.sh), else its ok/FAIL/skip lines
      n=$(sed -n 's/^\([0-9][0-9]*\) ok, \([0-9][0-9]*\) failed, \([0-9][0-9]*\) skipped$/\1 \2 \3/p' "$log" | tail -n 1)
      if [ -n "$n" ]; then set -- $n; echo $(($1 + $2 + $3)); else grep -cE '^(ok|FAIL|skip) ' "$log"; fi ;;
  esac
}

# The C compiler the pinned bayan builds src/driver with, as src/driver/cc.byn finds it ($BAYAN_CC, else zig, else cc, clang or gcc): its name
# and version line, so a compiler upgrade or a changed BAYAN_CC is another cache key.
cc_identity() {
  local n
  if [ -n "${BAYAN_CC:-}" ]; then echo "BAYAN_CC=$BAYAN_CC $($BAYAN_CC --version 2>&1 | head -n 1)"; return; fi
  if command -v zig >/dev/null 2>&1; then echo "zig $(zig version 2>&1 | head -n 1)"; return; fi
  for n in cc clang gcc; do
    if command -v "$n" >/dev/null 2>&1; then echo "$n $("$n" --version 2>&1 | head -n 1)"; return; fi
  done
  echo none
}

# The driver for golden, bayan and parity, built once on first use; empty with the reason in $driver_err when it cannot be had.
driver=""; driver_err=""; driver_tried=0
need_driver() {
  [ $driver_tried = 1 ] && { [ -n "$driver" ]; return; }
  driver_tried=1
  if [ -n "${BAYAN_EXE:-}" ]; then
    [ -x "$BAYAN_EXE" ] && driver=$BAYAN_EXE || driver_err="BAYAN_EXE=$BAYAN_EXE is not an executable"
  else
    local exe="$logs/bayan" pinned
    [ $os = windows ] && exe="$logs/bayan.exe"
    # the pinned bayan builds src/driver; its output is cached by unified cross-worktree key (scripts/stage1-cache.sh, Spec 039 R13),
    # sharing hits with bootstrap-build.sh and dev.sh when the pinned ref's bootstrap/ matches HEAD:bootstrap. Not with PINNED_BAYAN (tests).
    local ckey="" pin_ref pin_boot head_boot
    if pinned="$(bash scripts/pinned-bayan.sh 2>"$logs/driver.log")"; then
      if [ -z "${PINNED_BAYAN:-}" ]; then
        pin_ref="${PINNED_BAYAN_REF:-dev}"
        [ -n "${PINNED_BAYAN_REF:-}" ] || git rev-parse -q --verify "dev^{commit}" >/dev/null 2>&1 || pin_ref=origin/dev
        pin_boot="$(git rev-parse -q --verify "$pin_ref:bootstrap" 2>/dev/null || true)"
        head_boot="$(git rev-parse -q --verify "HEAD:bootstrap" 2>/dev/null || true)"
        if [ -z "$pin_boot" ] || [ "$pin_boot" = "$head_boot" ]; then
          ckey="$(bash scripts/stage1-cache.sh key)" || ckey=""
        else
          ckey="$(bash scripts/stage1-cache.sh key "pinned $pinned $(bash scripts/stage1-cache.sh identity)")" || ckey=""
        fi
      fi
      if [ -n "$ckey" ] && bash scripts/stage1-cache.sh get "$ckey" "$exe"; then driver=$exe
      elif "$pinned" build --mode safe --package src -o "$exe" src/driver >>"$logs/driver.log" 2>&1; then
        driver=$exe; [ -z "$ckey" ] || bash scripts/stage1-cache.sh put "$ckey" "$exe"
      fi
    fi
    if [ -z "$driver" ]; then
      driver_err="building src/driver failed; log: $logs/driver.log"
    fi
  fi
  [ -n "$driver" ] && export BAYAN_EXE="$driver"
  [ -n "$driver" ]
}

# Plan 058 task 6 (Q1412): every program a golden case builds runs the lowering's ownership verifier.
golden_run() {
  local gjobs="${golden_jobs:-$jobs}"
  if [ -n "$golden_opt" ] && [ -z "${BAYAN_GOLDEN_PROGRAM_BUILD:-}" ]; then
    BAYAN_VERIFY_OWNERSHIP=1 BAYAN_GOLDEN_PROGRAM_BUILD="--mode $golden_opt --split-c" "$driver" test tests/cases --jobs "$gjobs" $golden_cases
  else
    BAYAN_VERIFY_OWNERSHIP=1 "$driver" test tests/cases --jobs "$gjobs" $golden_cases
  fi
}

# with_shard <command...>: the command with BAYAN_TEST_SHARD set to --shard's value (the golden part only).
with_shard() { BAYAN_TEST_PROGRESS=1 BAYAN_TEST_SHARD="$shard" "$@"; }

# run_pool <fn> <item...>: runs `<fn> <item>` across up to $jobs background workers (bash 3.2, set -u safe),
# buffering each item's stdout+stderr into a temp file and flushing in argument order; returns 1 if any fails.
run_pool() (
  local fn=$1; shift
  [ $# -gt 0 ] || return 0
  local items=("$@") n=$# rc=0 item
  if [ "$jobs" -le 1 ] || [ "$n" -le 1 ]; then
    for item in "${items[@]}"; do
      "$fn" "$item" || rc=1
    done
    return $rc
  fi
  local tmpdir pids=() next_print=0 i=0 p
  tmpdir="$(mktemp -d "$logs/pool.XXXXXX")" || return 2
  on_signal() {
    local sp
    trap - INT TERM
    for sp in ${pids[@]+"${pids[@]}"}; do kill "$sp" 2>/dev/null; done
    wait 2>/dev/null
    rm -rf "$tmpdir"
    exit 130
  }
  trap 'rm -rf "$tmpdir"' EXIT
  trap on_signal INT TERM
  flush_done() {
    local irc
    while [ "$next_print" -lt "$n" ] && [ -f "$tmpdir/$next_print.rc" ]; do
      cat "$tmpdir/$next_print.out"
      irc="$(cat "$tmpdir/$next_print.rc")"
      [ "$irc" = 0 ] || rc=1
      next_print=$((next_print + 1))
    done
  }
  reap_pids() {
    local rp alive=()
    for rp in ${pids[@]+"${pids[@]}"}; do
      if kill -0 "$rp" 2>/dev/null; then
        alive+=("$rp")
      else
        wait "$rp" 2>/dev/null || true
      fi
    done
    pids=(${alive[@]+"${alive[@]}"})
  }
  for item in "${items[@]}"; do
    while [ ${#pids[@]} -ge "$jobs" ]; do
      reap_pids
      flush_done
      [ ${#pids[@]} -lt "$jobs" ] || sleep 0.05
    done
    (
      irc=0
      "$fn" "$item" >"$tmpdir/$i.out" 2>&1 || irc=$?
      printf '%d\n' "$irc" >"$tmpdir/$i.rc.tmp"
      mv "$tmpdir/$i.rc.tmp" "$tmpdir/$i.rc"
    ) &
    pids+=("$!")
    i=$((i + 1))
  done
  for p in ${pids[@]+"${pids[@]}"}; do
    wait "$p" 2>/dev/null || true
  done
  flush_done
  return $rc
)

bayan_test_one() {
  local target=$1
  echo "== $target"
  case "$target" in
    (src/*) BAYAN_VERIFY_OWNERSHIP=1 "$driver" test --package src "$target" ;;
    (*)     BAYAN_VERIFY_OWNERSHIP=1 "$driver" test "$target" ;;
  esac
}

bayan_tests() {
  local rc=0 d targets=()
  # L025 (bayan-emit --many in three modes over the seed corpora) runs 100-200 s on a loaded host: past the 60 s default
  # per-test timeout, well inside its own 120 s-per-run bound. Five minutes per test block; a caller's value wins.
  export BAYAN_TEST_TIMEOUT_MS=${BAYAN_TEST_TIMEOUT_MS:-300000}
  # Plan 062 item 1.1: every src/, lib/std/, and fuzz test block runs the lowering's ownership verifier.
  if [ $coverage = 1 ]; then
    BAYAN_VERIFY_OWNERSHIP=1 bash scripts/quality/coverage.sh || rc=1
  else
    for d in src/*/; do
      d=${d%/}
      grep -lq '^test "' "$d"/*.byn 2>/dev/null || continue
      targets+=("$d")
    done
  fi
  for d in lib/std/*/; do
    [ -d "$d" ] || continue
    targets+=("${d%/}")
  done
  targets+=("tools/fuzz/region-gen.byn")
  run_pool bayan_test_one ${targets[@]+"${targets[@]}"} || rc=1
  return $rc
}

parity_test_one() {
  bash scripts/parity/run.sh "$1" --impl "$parity_exe"
}

# Each CLI parity tool against the driver; run.sh runs the cases in their own work directories, so the path is absolute.
parity_run() {
  local d parity_exe=$driver tools=()
  case "$parity_exe" in (/*) ;; (*) parity_exe="$root/$parity_exe" ;; esac
  for d in tests/parity/cli-*/; do
    [ -d "$d" ] || continue
    d=${d%/}
    tools+=("${d#tests/parity/}")
  done
  run_pool parity_test_one ${tools[@]+"${tools[@]}"}
}

# The result cache (spec 020 T9): rkey is the run's key when on or record computed it, else empty and nothing is recorded;
# hits holds `<part>:<entry id>` words, sampled the hit parts that rerun, reused the R24 lines of the parts not started.
rkey=""; allow=""; hits=""; sampled=" "; reused=""; nreused=0; treused=0; nrun=0; nsampled=0; nbarred=0
scripts_docs=0  # 1: --only scripts or `quick` put docs in the scripts part, which then never reuses a cached pass

# result_cache <sub-command> <args...>: tools/selfhost/result-cache.byn, run by the driver. Under --shard it sees
# BAYAN_TEST_SHARD as the golden part does, so that env row's value is in every key, lookup and store of the run (R4): a
# shard's pass is never reused by a full run or another shard.
result_cache() (
  [ -z "$shard" ] || export BAYAN_TEST_SHARD="$shard"
  if [ -n "${TEST_SH_RESULT_CACHE:-}" ]; then "$TEST_SH_RESULT_CACHE" "$@"
  elif [ -n "${BAYAN_EXE:-}" ]; then "$BAYAN_EXE" run tools/selfhost/result-cache.byn -- "$@"
  else echo "result cache: key unavailable: BAYAN_EXE is not set"; return 2; fi
)

# in_sample <sha256 hex>: whether a hit's SHA-256(commit + part) falls in the first 5% of the range (R16, Q1291 (b)): its first
# 8 hex digits, times 20, under 2^32. Per hit, so a run may rerun none; scripts/selfhost/wp1-test.sh applies the same rule.
in_sample() { [ $((16#${1:0:8} * 20)) -lt 4294967296 ]; }

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then printf '%s' "$1" | sha256sum; else printf '%s' "$1" | shasum -a 256; fi | cut -d ' ' -f 1
}

# The store directory as result-cache.byn's storeDir picks it.
store_dir() {
  if [ -n "${BAYAN_RESULT_CACHE_DIR:-}" ]; then echo "$BAYAN_RESULT_CACHE_DIR"
  elif [ -n "${XDG_CACHE_HOME:-}" ]; then echo "$XDG_CACHE_HOME/bayan-results"
  else echo "${HOME:-.}/.cache/bayan-results"; fi
}

# asked <part>: whether --only and --skip leave the part in.
asked() {
  if [ -n "$only_list" ]; then case "$only_list" in (*" $1 "*) ;; (*) return 1 ;; esac; fi
  case "$skips " in (*" $1 "*) return 1 ;; esac
}

hit_of() { local h; for h in $hits; do [ "${h%%:*}" = "$1" ] && { echo "${h#*:}"; return; }; done; }

# reuse <part> <entry id>: reports a hit that is not started (R24), its tests, commit, date and host read from the entry.
reuse() {
  local name=$1 id=$2 entry n c d h
  entry="$(store_dir)/v1/parts/$name/$id.json"
  n=$(sed -n 's/.*"tests":\[{"name":"[^"]*","count":\([0-9][0-9]*\).*/\1/p' "$entry" 2>/dev/null)
  c=$(sed -n 's/.*"recorded":{"commit":"\([^"]*\)".*/\1/p' "$entry" 2>/dev/null)
  d=$(sed -n 's/.*"recorded":{[^}]*"date":"\([^"]*\)".*/\1/p' "$entry" 2>/dev/null)
  h=$(sed -n 's/.*"recorded":{[^}]*"host":"\([^"]*\)".*/\1/p' "$entry" 2>/dev/null)
  [ -n "$n" ] || n=0
  summary "$name" reused 0 "$n tests from ${c:0:8} $d $h, not run (entry $id)"
  unit_row "$name" skip 0 0
  nreused=$((nreused + 1)); treused=$((treused + n))
  reused="${reused}reused $name ($n tests) from ${c:0:8} $d $h
"
}

# scrubbed <command...>: the command in a subshell holding only the allow-listed variables (R4) and BAYAN_CACHE, the run's
# new empty program cache (R6): env -i plus the list, with the shell functions still callable.
scrubbed() (
  local v
  for v in $(compgen -e); do
    case "$allow" in (*" $v "*) ;; (*) unset "$v" 2>/dev/null ;; esac
  done
  export BAYAN_CACHE="$logs/bayan-cache"
  "$@"
)

run_part() { if [ -n "$rkey" ]; then scrubbed "$@"; else "$@"; fi; }

# part <name> <stub override> <detail> <command...>: runs the command into <name>.log and prints the summary line.
part() {
  local name=$1 stub=$2 detail=$3 start rc secs id="" sout src; shift 3
  if [ -n "$only_list" ]; then case "$only_list" in (*" $name "*) ;; (*) unit_row "$name" skip 0 0; return 0 ;; esac; fi
  case "$skips " in (*" $name "*) unit_row "$name" skip 0 0; return 0 ;; esac
  [ -z "$rkey" ] || [ $rcache != on ] || id=$(hit_of "$name")
  [ "$name$scripts_docs" != scripts1 ] || id=""
  if [ -n "$id" ]; then
    case "$sampled" in (*" $name "*) ;; (*) reuse "$name" "$id"; return 0 ;; esac
  fi
  start=$(date +%s)
  if [ -n "$stub" ]; then
    run_part "$@" >"$logs/$name.log" 2>&1; rc=$?
  elif { [ "$name" = golden ] || [ "$name" = bayan ] || [ "$name" = parity ]; } && ! need_driver; then
    echo "$driver_err" >"$logs/$name.log"; rc=1; detail="$driver_err"
  else
    run_part "$@" >"$logs/$name.log" 2>&1; rc=$?
  fi
  secs=$(( $(date +%s) - start ))
  unit_row "$name" $([ $rc = 0 ] && echo pass || echo fail) "$(unit_tests "$name" "$logs/$name.log")" "$secs"
  if [ $rc = 0 ]; then
    summary "$name" pass $secs "$detail"
  else
    summary "$name" FAIL $secs "$detail (exit $rc; log: $logs/$name.log)"
    grep -E '^(failed|timed out) |^  ✗ ' "$logs/$name.log" | head -n 40 | sed 's/^/    /'
    tail -n 20 "$logs/$name.log" | sed 's/^/    /'
    failed="$failed $name"
  fi
  [ -n "$rkey" ] || return 0
  nrun=$((nrun + 1))
  if [ -n "$id" ]; then
    nsampled=$((nsampled + 1))
    if [ $rc != 0 ]; then
      echo "SOUNDNESS: $name: entry $id was a reused pass and did not pass when rerun as the sample (R16)"
      printf 'bar\t%s\t%s\n' "$name" "rerun as the result cache's sample, it did not pass under the key of its reused pass"
    fi
  fi
  sout=$(result_cache store "$name" "$logs/units.tsv" "$root" 2>&1); src=$?
  [ -z "$sout" ] || printf '%s\n' "$sout" | sed 's/^/    /'
  [ $src = 0 ] || echo "    result cache: store $name exited $src"
}

# skip <name> <reason>
skip() {
  if [ -n "$only_list" ]; then case "$only_list" in (*" $1 "*) ;; (*) unit_row "$1" skip 0 0; return 0 ;; esac; fi
  case "$skips " in (*" $1 "*) unit_row "$1" skip 0 0; return 0 ;; esac
  summary "$1" skip 0 "$2"
  unit_row "$1" skip 0 0
}

# on and record: the key once (R12: a host without it says why and runs every part unrecorded); on: one lookup per asked part,
# then the sample of the hits.
if [ $rcache != off ]; then
  # the driver runs result-cache.byn, so it is built (and BAYAN_EXE exported) before the key, not first by the golden part
  if [ -z "${TEST_SH_RESULT_CACHE:-}" ] && ! need_driver; then
    kout="result cache: key unavailable: $driver_err"; krc=2
  else
    kout=$(result_cache key "$root" 2>&1); krc=$?
  fi
  [ $krc != 0 ] || rkey=$(printf '%s\n' "$kout" | sed -n 's/^key: //p' | head -n 1)
  if [ -z "$rkey" ]; then
    kline=$(printf '%s\n' "$kout" | grep '^result cache: key unavailable: ' | head -n 1)
    echo "${kline:-result cache: key unavailable: key exited $krc: $(printf '%s\n' "$kout" | head -n 1)}"
  else
    allow=" $(awk -F '\t' '$1 == "env" || $1 == "env-file" || $1 == "env-out" { printf "%s ", $2 }' scripts/selfhost/result-cache.tsv) "
    mkdir -p "$logs/bayan-cache"
  fi
fi
if [ -n "$rkey" ] && [ $rcache = on ]; then
  for p in golden bayan parity scripts repo runtime docs; do
    asked $p || continue
    lout=$(result_cache lookup $p "$root" 2>&1); lrc=$?
    id=$(printf '%s\n' "$lout" | sed -n "s/^hit $p \([^ ][^ ]*\)\$/\1/p" | head -n 1)
    if [ $lrc != 0 ]; then echo "result cache: lookup $p exited $lrc: $(printf '%s\n' "$lout" | tail -n 1)"
    elif [ -n "$id" ]; then hits="$hits $p:$id"
    elif grep -q "^miss $p: barred: " <<<"$lout"; then nbarred=$((nbarred + 1)); fi
  done
  nhits=$(echo $hits | wc -w | tr -d ' ')
  if [ "$nhits" -gt 0 ]; then
    commit=$(git rev-parse HEAD 2>/dev/null)
    sampled=" "; for h in $hits; do in_sample "$(sha256_of "$commit${h%%:*}")" && sampled="$sampled${h%%:*} "; done
  fi
fi

# Overlap golden with non-golden parts when --parallel-parts (or BAYAN_PARALLEL_PARTS=1) is requested, result-cache is off,
# golden is asked, and at least one other part is asked. Output and units.tsv stay in canonical part order.
run_parallel_golden=0
if [ "$parallel_parts" = 1 ] && [ "$rcache" = off ] && asked golden; then
  for _p in bayan parity scripts repo runtime docs; do
    if asked "$_p"; then run_parallel_golden=1; break; fi
  done
fi

shard_detail=""; [ -z "$shard" ] || shard_detail=", shard $shard"
shard_detail="$shard_detail${golden_cases:+,$golden_cases}"
golden_pid=""; golden_jobs="$jobs"; other_jobs="$jobs"
if [ "$run_parallel_golden" = 1 ]; then
  if [ "$jobs" -ge 4 ]; then
    other_jobs=$((jobs / 4))
    [ "$other_jobs" -ge 2 ] || other_jobs=2
    golden_jobs=$((jobs - other_jobs))
    [ "$golden_jobs" -ge 1 ] || golden_jobs=1
  fi
  # Pre-build driver once before forking so golden and bayan/parity share it without racing.
  if [ -z "${TEST_SH_GOLDEN:-}" ] || { asked bayan && [ -z "${TEST_SH_BAYAN:-}" ]; } || { asked parity && [ "$os" != windows ] && [ -z "${TEST_SH_PARITY:-}" ]; }; then
    need_driver || true
  fi
  (
    logs_unit="$logs/golden.units.tsv"
    unit_row() { printf '%s\t%s\t%s\t%s\n' "$1" "$2" "$3" "$4" >>"$logs_unit"; }
    failed=""
    if [ -n "${TEST_SH_GOLDEN:-}" ]; then part golden "$TEST_SH_GOLDEN" "golden cases$shard_detail" with_shard "$TEST_SH_GOLDEN" --jobs "$golden_jobs" $golden_cases
    else part golden "" "bayan test tests/cases --jobs $golden_jobs$shard_detail" with_shard golden_run; fi
    [ -z "$failed" ] || printf '%s\n' "$failed" >"$logs/golden.failed"
  ) >"$logs/golden.summary" 2>&1 &
  golden_pid=$!
  jobs="$other_jobs"
else
  if [ -n "${TEST_SH_GOLDEN:-}" ]; then part golden "$TEST_SH_GOLDEN" "golden cases$shard_detail" with_shard "$TEST_SH_GOLDEN" --jobs "$jobs" $golden_cases
  else part golden "" "bayan test tests/cases --jobs $jobs$shard_detail" with_shard golden_run; fi
fi

if [ -n "${TEST_SH_BAYAN:-}" ]; then part bayan "$TEST_SH_BAYAN" "Bayān tests" "$TEST_SH_BAYAN"
elif [ $coverage = 1 ]; then part bayan "" "test blocks of src/ under coverage and the ratchet, lib/std/ and tools/fuzz/region-gen.byn" bayan_tests
else part bayan "" "test blocks of src/, lib/std/ and tools/fuzz/region-gen.byn" bayan_tests; fi

if [ -n "${TEST_SH_PARITY:-}" ]; then part parity "$TEST_SH_PARITY" "CLI parity cases" "$TEST_SH_PARITY"
elif [ $os = windows ]; then skip parity "the CLI parity cases run on Linux and macOS only (bash steps, symlinks)"
else part parity "" "scripts/parity/run.sh cli-* against the driver" parity_run; fi

if [ "$noslow" = 1 ]; then
  groups="fast"; [ $os = linux ] && groups="fast docs"
else
  groups="unix"; [ $os = linux ] && groups="unix docs"
fi
[ -z "${SCRIPT_TESTS_GROUPS:-}" ] || groups=$SCRIPT_TESTS_GROUPS
# docs is its own part (T13b): the scripts part gets the groups less `docs`; `quick` holds docs already, so then no docs part.
sgroups=""; docs=0
for g in $groups; do
  case "$g" in (docs) docs=1 ;; (*) sgroups="$sgroups $g" ;; esac
done
sgroups=${sgroups# }
# --only scripts keeps the groups whole, docs included: callers know no docs part word (--skip, as ci.yml does, leaves them split)
[ "$only" != scripts ] || { sgroups=$groups; scripts_docs=$docs; }
# quick holds docs too: no docs part, and the scripts part, which runs docs, never reuses a cached pass (Q1292 (b))
case " $groups " in (*" quick "*) docs=0; scripts_docs=1 ;; esac
if [ -n "${TEST_SH_SCRIPTS:-}" ]; then part scripts "$TEST_SH_SCRIPTS" "script tests" "$TEST_SH_SCRIPTS"
elif [ $os = windows ]; then skip scripts "the script tests run on the Linux and macOS jobs only (ci.yml)"
elif [ -z "$sgroups" ]; then skip scripts "the groups hold only docs, which have their own part"
else part scripts "" "scripts/ci/script-tests.sh $sgroups no-repo" env SCRIPT_TESTS_JOBS="${SCRIPT_TESTS_JOBS:-$jobs}" "$BASH" scripts/ci/script-tests.sh $sgroups no-repo; fi

if [ -n "${TEST_SH_REPO:-}" ]; then part repo "$TEST_SH_REPO" "script tests that read the checkout's .git" "$TEST_SH_REPO"
elif [ $os = windows ]; then skip repo "the script tests run on the Linux and macOS jobs only (ci.yml)"
else part repo "" "scripts/ci/script-tests.sh $groups only-repo" env SCRIPT_TESTS_JOBS="${SCRIPT_TESTS_JOBS:-$jobs}" "$BASH" scripts/ci/script-tests.sh $groups only-repo; fi

if [ -n "${TEST_SH_RUNTIME:-}" ]; then part runtime "$TEST_SH_RUNTIME" "runtime C tests" "$TEST_SH_RUNTIME"
elif [ -z "${CC:-}" ] && ! command -v cc >/dev/null 2>&1 && ! command -v zig >/dev/null 2>&1; then
  skip runtime "no C compiler: set CC, or install cc or zig"
else part runtime "" "runtime/tests/run.sh" bash runtime/tests/run.sh; fi

if [ -n "${TEST_SH_DOCS:-}" ]; then part docs "$TEST_SH_DOCS" "docs script tests" "$TEST_SH_DOCS"
elif [ $os = windows ]; then skip docs "the script tests run on the Linux and macOS jobs only (ci.yml)"
elif [ $docs = 0 ]; then skip docs "the script-test groups do not hold docs (Linux runs them by default)"
else part docs "" "scripts/ci/script-tests.sh docs" env SCRIPT_TESTS_JOBS="${SCRIPT_TESTS_JOBS:-$jobs}" "$BASH" scripts/ci/script-tests.sh docs; fi

if [ -n "$golden_pid" ]; then
  wait "$golden_pid" 2>/dev/null || true
  [ ! -f "$logs/golden.summary" ] || cat "$logs/golden.summary"
  if [ -f "$logs/golden.units.tsv" ]; then
    if [ -f "$logs/units.tsv" ]; then
      cat "$logs/golden.units.tsv" "$logs/units.tsv" >"$logs/units.tsv.tmp" && mv "$logs/units.tsv.tmp" "$logs/units.tsv"
    else
      mv "$logs/golden.units.tsv" "$logs/units.tsv"
    fi
  fi
  if [ -s "$logs/golden.failed" ]; then
    failed=" golden$failed"
  fi
fi

if [ $rcache = off ]; then echo "result cache: off"
elif [ -n "$rkey" ]; then
  echo "result cache: $nreused parts ($treused tests) reused from cache, $nrun parts run, $nsampled reused parts rerun as a sample, $nbarred barred"
  printf '%s' "$reused"
fi
if [ -n "$failed" ]; then echo "test: FAILED$failed"; exit 1; fi
# BAYAN_TEST_KEEP_UNITS=1 keeps the log directory (and units.tsv) of a passing run too, for the nightly's shadow step.
if [ "${BAYAN_TEST_KEEP_UNITS:-}" = 1 ]; then echo "test: units kept in $logs"; else rm -rf "$logs"; fi
echo "test: all passed"

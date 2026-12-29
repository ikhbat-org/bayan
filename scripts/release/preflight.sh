#!/usr/bin/env bash
# The release workflow's Linux steps that ci.yml does not run, before the owner is asked to merge main and dispatch a dry run
# (they first ran in release dry run 46162921184, which failed both).
#   bash scripts/release/preflight.sh [--host local|wp1|bt01|wsl[,...]] [--only <step[,...]>] [--dry-run]
#   bash scripts/release/preflight.sh --status [--host ...]
# Steps (Linux hosts: local, bt01, wsl):
#   memory-gate     release.yml's memory-gate job: bash scripts/release/memory-gate.sh, without the caller's BAYAN_TEST_TIMEOUT_MS
#                   and BAYAN_TEST_TIME_SCALE (the job sets neither; wp1-test.sh sets both), with the zig cache of scripts/ci/env.sh
#   nightly-modes   laws-nightly.yml's "Run cases under coverage, mutate, ownership and libc" step: scripts/ci/nightly-modes.sh --jobs 4
#   laws            laws-nightly.yml's "Laws (full tier)" step: scripts/selfhost/pre-push-laws.sh with that step's env
#   lsan            release.yml's leak-check job: scripts/hardening/sanitize.sh --lsan with the stage-1 driver (spec 039 R4)
#   filc            release.yml's filc job: cached Fil-C via scripts/hardening/install-filc.sh + scripts/hardening/filc.sh (spec 039 R4)
#   freeze-reexport local frozen-file manifest and re-export metadata check (scripts/ci/freeze-check.sh HEAD + ddc.yml prerequisites, spec 039 R4)
# --only <step[,...]> (alias --step, repeatable) runs only the named step(s) for targeted re-runs.
# laws and nightly-modes run through the stage-1 driver of scripts/bootstrap-build.sh, as laws-nightly.yml's build step does;
# release.yml calls laws-nightly.yml, and before 2026-12-11 neither ran anywhere before the tag (v0.5.2 failed both after tagging).
# (laws-nightly.yml's l028 shards left with L028's retirement, 6003198bc.)
# Live progress (owner rule: a long step is never silent): before each step it prints `preflight: <step> start <UTC time>`; the step's
# output streams line by line into tmp/release-preflight/<step>.log while it runs (tail -f it), and
# tmp/release-preflight/status (and status.<host>) holds one line, `host=<h> step=<s> started=<epoch> ended=<epoch|> last=<last line>`,
# updated on every line. `--status` prints, per host (--host's list, else every host with a status file), the current step, its
# elapsed time and the last progress line, from those files (the wp1 and bt01 ones mirror the remote log while it runs).
# --host takes one host or a comma list (`--host bt01,wp1`); the hosts run IN PARALLEL, each with its own log, and the result fails
# if any host fails. Each host ends with `preflight: <host> PASS|FAIL <seconds>s`. With several hosts the remote step lines are
# printed with a `[host] ` prefix after that host's run.
# local (the default) runs the steps here and prints `preflight: <step> PASS|FAIL <seconds>s` for each; a step's output is in
# tmp/release-preflight/<step>.log.
# bt01 (bayan-test01, Linux, the right host for these Linux steps) runs `preflight.sh --host local` there through
# scripts/hosts/run.sh (step `script`, clone `preflight`; a commit's bundle, so commit first). Its log tmp/release-preflight/bt01.log
# is written as the host prints (tail -f it); PREFLIGHT_BT01 replaces the run.sh command (tests).
# wsl is the same Linux run on wp1's Debian WSL (run.sh --host wp1, clone `preflight` on the WSL's own disk, never /mnt/c),
# capped at PREFLIGHT_WSL_MEM (default 16G): the Linux host when bt01 cannot be reached (owner 2026-12-18).
# wp1 runs `preflight.sh --host local` on wp1 through scripts/selfhost/wp1-test.sh (script:scripts/release/preflight.sh): the
# current branch's commit, not the working tree, so commit first. wp1-test.sh appends the remote output to its record
# (tmp/<WIN_HOST, default wp1>/<sha>.script.out) as it runs; preflight.sh mirrors that record into tmp/release-preflight/wp1.log every
# PREFLIGHT_POLL_S (default 10) seconds, so `tail -f tmp/release-preflight/wp1.log` works. It prints the remote step lines, then
# `preflight: wp1 PASS|FAIL <seconds>s`. wp1 runs Git Bash, where memory-gate.sh's bound blocks are pending (Windows), so it is not
# a Linux run of them; it prints a line saying so before its steps. PREFLIGHT_WP1 replaces the wp1-test.sh command (tests).
# --dry-run prints the steps and their commands and runs nothing.
# Exit 1 when any step fails, 2 on a usage error. bash 3.2.
set -uo pipefail
# R13 (spec 020): a release never reuses a test result and records nothing; an inherited `on` is overridden.
export BAYAN_RESULT_CACHE=off
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root" || exit 2

hosts=""; only_steps=""; dry=0; status_only=0
all_steps="memory-gate nightly-modes laws lsan filc freeze-reexport"
wp1_default_steps="memory-gate nightly-modes laws"
while [ $# -gt 0 ]; do
  case "$1" in
    (--host) [ $# -ge 2 ] || { echo "preflight: --host expects local, wp1, bt01 or wsl (comma list)" >&2; exit 2; }
      case ",$2," in (*,,*|,,) echo "preflight: empty host in '$2'" >&2; exit 2 ;; esac
      for h in $(echo "$2" | tr , ' '); do
        case "$h" in (wp1|bt01|wsl|local) ;; (*) echo "preflight: unknown host '$h' (local, wp1, bt01, wsl)" >&2; exit 2 ;; esac
      done
      hosts=$(echo "$2" | tr , ' '); shift 2 ;;
    (--only|--step) [ $# -ge 2 ] || { echo "preflight: $1 expects a step name (comma list)" >&2; exit 2; }
      case ",$2," in (*,,*|,,) echo "preflight: empty step in '$2'" >&2; exit 2 ;; esac
      for st in $(echo "$2" | tr , ' '); do
        case "$st" in
          (memory-gate|nightly-modes|laws|lsan|filc|freeze-reexport)
            case " $only_steps " in (*" $st "*) ;; (*) only_steps="${only_steps:+$only_steps }$st" ;; esac ;;
          (*) echo "preflight: unknown step '$st' ($all_steps)" >&2; exit 2 ;;
        esac
      done
      shift 2 ;;
    (--dry-run) dry=1; shift ;;
    (--status) status_only=1; shift ;;
    (*) echo "preflight: unexpected argument '$1' (--host local|wp1|bt01|wsl[,...], --only <step[,...]>, --dry-run, --status)" >&2; exit 2 ;;
  esac
done
sd=tmp/release-preflight
now() { date +%s; }
stamp() { date -u +%Y-%m-%dT%H:%M:%SZ; }

# --status: per host, the step, its elapsed time and the last progress line
if [ $status_only = 1 ]; then
  list="$hosts"
  if [ -z "$list" ]; then
    for f in "$sd"/status.*; do [ -f "$f" ] && list="$list ${f##*/status.}"; done
  fi
  [ -n "$list" ] || { echo "preflight: no status (nothing ran here: $sd/status.<host> is missing)"; exit 0; }
  for h in $list; do
    f="$sd/status.$h"
    if [ ! -f "$f" ]; then echo "preflight: status $h: no status file"; continue; fi
    l=$(head -1 "$f")
    st=$(echo "$l" | sed -n 's/^host=[^ ]* step=\([^ ]*\) started=.*/\1/p')
    t0=$(echo "$l" | sed -n 's/.* started=\([0-9]*\) ended=.*/\1/p')
    t1=$(echo "$l" | sed -n 's/.* ended=\([0-9]*\) last=.*/\1/p')
    last=$(echo "$l" | sed -n 's/.* last=//p')
    [ -n "$t0" ] || { echo "preflight: status $h: unreadable ($f)"; continue; }
    if [ -n "$t1" ]; then echo "preflight: status $h: $st, finished after $((t1 - t0))s, last: $last"
    else echo "preflight: status $h: step $st, elapsed $(( $(now) - t0 ))s, last: $last"; fi
  done
  exit 0
fi
[ -n "$hosts" ] || hosts=local

# laws-nightly.yml's order: nightly-modes before laws (owner 2026-12-12, ask 9 (a)), followed by Linux release hardening
# and frozen-reexport metadata checks (spec 039 R4).
steps_for_host() {
  if [ -n "$only_steps" ]; then echo "$only_steps"; return 0; fi
  case "$1" in
    (wp1) echo "$wp1_default_steps" ;;
    (*) echo "$all_steps" ;;
  esac
}
# laws-nightly.yml's "Laws (full tier)" env, verbatim; its job env PINNED_BAYAN_REF=HEAD holds for laws and nightly-modes
laws_left="L043 L004 L011 L014"

# cmd <step>: the command the step runs, as one line
cmd() {
  case "$1" in
    (memory-gate) echo "env -u BAYAN_TEST_TIMEOUT_MS -u BAYAN_TEST_TIME_SCALE bash scripts/release/memory-gate.sh" ;;
    (laws) echo "PINNED_BAYAN_REF=HEAD BAYAN_TEST_TIME_SCALE=3 BAYAN_TEST_TIMEOUT_MS=600000 BAYAN_LAWS_LEFT=\"$laws_left\" bash scripts/selfhost/pre-push-laws.sh" ;;
    (nightly-modes) echo "PINNED_BAYAN_REF=HEAD bash scripts/ci/nightly-modes.sh --jobs 4" ;;
    (lsan) echo "bash scripts/hardening/sanitize.sh --lsan" ;;
    (filc) echo 'FILC_CC="$(bash scripts/hardening/install-filc.sh)" bash scripts/hardening/filc.sh' ;;
    (freeze-reexport) echo "bash scripts/ci/freeze-check.sh HEAD (plus ddc.yml re-export metadata check)" ;;
  esac
}

# Local frozen-manifest + ddc.yml re-export prerequisites check (spec 039 R4).
freeze_reexport_check() {
  local export_sha freeze_sha
  bash scripts/ci/freeze-check.sh HEAD || return $?
  [ -f tests/cases/FREEZE.tsv ] || { echo "freeze-reexport: missing tests/cases/FREEZE.tsv" >&2; return 1; }
  [ -s tests/cases/EXPORT.tsv ] || { echo "freeze-reexport: missing or empty tests/cases/EXPORT.tsv" >&2; return 1; }
  [ -f scripts/selfhost/reexport-check.sh ] || { echo "freeze-reexport: missing scripts/selfhost/reexport-check.sh" >&2; return 1; }
  export_sha="$(awk -F'\t' '$1 == "export" { print $3 }' tests/cases/FREEZE.tsv)"
  case "$export_sha" in
    ([0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]*) ;;
    (*) echo "freeze-reexport: invalid export sha '$export_sha' in tests/cases/FREEZE.tsv" >&2; return 1 ;;
  esac
  freeze_sha="$(sed -n 's/^freeze="\${REEXPORT_FREEZE:-\([0-9a-f]*\)}"$/\1/p' scripts/selfhost/reexport-check.sh)"
  case "$freeze_sha" in
    ([0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]*) ;;
    (*) echo "freeze-reexport: invalid REEXPORT_FREEZE sha '$freeze_sha' in scripts/selfhost/reexport-check.sh" >&2; return 1 ;;
  esac
  if [ -f src/semantics/codes.byn ] && grep -q '"BYN2300"' src/semantics/codes.byn; then
    [ -f scripts/docs/renumber-codes.sh ] || { echo "freeze-reexport: missing scripts/docs/renumber-codes.sh for BYN2300 re-export" >&2; return 1; }
  fi
  echo "freeze-reexport: ok (export=${export_sha:0:12} freeze=${freeze_sha:0:12})"
}

# status_write <host> <step> <started> <ended|""> <last>: the one-line status files
status_write() {
  local l="host=$1 step=$2 started=$3 ended=$4 last=$(printf '%s' "$5" | tr -d '\r' | cut -c1-200)"
  mkdir -p "$sd"
  printf '%s\n' "$l" > "$sd/status.$1.tmp" && mv "$sd/status.$1.tmp" "$sd/status.$1"
  printf '%s\n' "$l" > "$sd/status.tmp.$1" && mv "$sd/status.tmp.$1" "$sd/status"
}
# stream <host> <step> <started> <log>: stdin to the log and the status, line by line
stream() {
  local l
  : > "$4"
  while IFS= read -r l || [ -n "$l" ]; do
    printf '%s\n' "$l" >> "$4"
    [ -z "$l" ] || status_write "$1" "$2" "$3" "" "$l"
  done
}
# remote_step <logfile>: the step a remote log has reached, from its last `preflight: <step> start` line
remote_step() { local s; s=$(grep -a '^preflight: .* start' "$1" 2>/dev/null | tail -1 | sed 's/^preflight: \([^ ]*\) start.*/\1/'); echo "${s:-starting}"; }
last_line() { grep -av '^[[:space:]]*$' "$1" 2>/dev/null | tail -1; }

dry_host() {
  local br hsteps only_arg=""
  hsteps="$(steps_for_host "$1")"
  [ -z "$only_steps" ] || only_arg=" --only $(echo "$only_steps" | tr ' ' ,)"
  case "$1" in
    (local) for s in $hsteps; do echo "$s: $(cmd "$s")"; done ;;
    (wp1) br="$(git rev-parse --abbrev-ref HEAD)"
      echo "wp1: ${PREFLIGHT_WP1:-bash scripts/selfhost/wp1-test.sh} $br script:scripts/release/preflight.sh --host local$only_arg"
      for s in $hsteps; do echo "  $s: $(cmd "$s")"; done ;;
    (bt01) echo "bt01: ${PREFLIGHT_BT01:-bash scripts/hosts/run.sh} --host bayan-test01 --clone preflight --log $sd/bt01.log script scripts/release/preflight.sh --host local$only_arg"
      for s in $hsteps; do echo "  $s: $(cmd "$s")"; done ;;
    (wsl) echo "wsl: ${PREFLIGHT_BT01:-bash scripts/hosts/run.sh} --host wp1 --mem ${PREFLIGHT_WSL_MEM:-16G} --clone preflight --log $sd/wsl.log script scripts/release/preflight.sh --host local$only_arg"
      for s in $hsteps; do echo "  $s: $(cmd "$s")"; done ;;
  esac
}

# remote_host <host>: wp1, bt01 or wsl; runs `preflight.sh --host local` there, mirrors its log, prints the remote step lines and the result
remote_host() {
  local h=$1 br run rec log rlog t0 pid rc t how pfx="" only_csv=""
  [ "$(echo $hosts | wc -w | tr -d ' ')" -le 1 ] || pfx="[$h] "
  [ -z "$only_steps" ] || only_csv="$(echo "$only_steps" | tr ' ' ,)"
  br="$(git rev-parse --abbrev-ref HEAD)"
  [ "$br" != HEAD ] || { echo "preflight: --host $h needs a branch checked out (it ships a branch)" >&2; return 2; }
  mkdir -p "$sd"; log="$sd/$h.log"; rlog="$sd/$h.runner.log"; : > "$log"
  t0=$(now); status_write "$h" starting "$t0" "" "starting"
  if [ "$h" = wp1 ]; then
    run="${PREFLIGHT_WP1:-bash scripts/selfhost/wp1-test.sh}"
    rec="tmp/${WIN_HOST:-wp1}/$(git rev-parse HEAD).script.out"; rm -f "$rec"  # an earlier run's record must not stand for this one
    echo "preflight: wp1 runs Git Bash, where memory-gate.sh's bound blocks (bayan-lsp, driver bound:, spec 027) are pending and its pending/none-passed checks are skipped"
    echo "preflight: wp1 start $(stamp); live log: tail -f $log"
    if [ -n "$only_csv" ]; then
      $run "$br" script:scripts/release/preflight.sh --host local --only "$only_csv" > "$rlog" 2>&1 &
    else
      $run "$br" script:scripts/release/preflight.sh --host local > "$rlog" 2>&1 &
    fi
  else
    run="${PREFLIGHT_BT01:-bash scripts/hosts/run.sh}"; rec="$log"
    echo "preflight: $h start $(stamp); live log: tail -f $log"
    if [ "$h" = wsl ]; then
      if [ -n "$only_csv" ]; then
        $run --host wp1 --mem "${PREFLIGHT_WSL_MEM:-16G}" --clone preflight --log "$log" script scripts/release/preflight.sh --host local --only "$only_csv" > "$rlog" 2>&1 &
      else
        $run --host wp1 --mem "${PREFLIGHT_WSL_MEM:-16G}" --clone preflight --log "$log" script scripts/release/preflight.sh --host local > "$rlog" 2>&1 &
      fi
    else
      if [ -n "$only_csv" ]; then
        $run --host bayan-test01 --clone preflight --log "$log" script scripts/release/preflight.sh --host local --only "$only_csv" > "$rlog" 2>&1 &
      else
        $run --host bayan-test01 --clone preflight --log "$log" script scripts/release/preflight.sh --host local > "$rlog" 2>&1 &
      fi
    fi
  fi
  pid=$!
  while :; do
    alive=1; kill -0 "$pid" 2>/dev/null || alive=0
    [ "$h" != wp1 ] || [ ! -f "$rec" ] || tr -d '\r' < "$rec" > "$log"
    status_write "$h" "$(remote_step "$log")" "$t0" "" "$(last_line "$log")"
    [ $alive = 1 ] || break
    sleep "${PREFLIGHT_POLL_S:-10}"
  done
  wait "$pid"; rc=$?
  t=$(( $(now) - t0 ))
  [ "$h" != wp1 ] || { [ ! -f "$rec" ] || tr -d '\r' < "$rec" > "$log"; cat "$rlog" >> "$log"; }
  if [ -f "$rec" ]; then grep -a '^preflight: ' "$rec" | grep -av -e "^preflight: $h " -e '^preflight: local ' -e ' start ' | sed "s/^/$pfx/"; fi
  # wp1-test.sh replays a pass of the same tree from its cache without running wp1; say so
  how=""; [ "$h" = wp1 ] && [ -f "$rec" ] && grep -q "^cached: " "$rec" && how=" (cached: this tree passed before, wp1 not run)"
  if [ $rc = 0 ]; then
    status_write "$h" PASS "$t0" "$(now)" "$(last_line "$log")"; echo "preflight: $h PASS ${t}s$how"; return 0
  fi
  status_write "$h" FAIL "$t0" "$(now)" "$(last_line "$log")"
  echo "preflight: $h FAIL ${t}s (exit $rc; $log, $rlog)"; return 1
}

# local_host: the steps here
local_host() {
  local s t0 t0h rc t exe="" brc=0 log failed=0 run_steps needs_build=0
  . scripts/ci/env.sh
  mkdir -p "$sd"
  t0h=$(now)
  if [ -n "$only_steps" ]; then
    run_steps="$only_steps"
  else
    case "$(uname -s)" in
      (MINGW*|MSYS*|CYGWIN*) run_steps="$wp1_default_steps" ;;
      (*) run_steps="$all_steps" ;;
    esac
  fi
  for s in $run_steps; do
    case "$s" in (freeze-reexport) ;; (*) needs_build=1 ;; esac
  done
  # laws, nightly-modes, lsan, and filc need the stage-1 driver; after a failed build every step is skipped
  if [ $needs_build = 1 ]; then
    t0=$(now)
    echo "preflight: build start $(stamp)"
    status_write local build "$t0" "" "build: see $sd/build.log"
    exe="$(bash scripts/bootstrap-build.sh 2> "$sd/build.log")"; brc=$?
    if [ $brc = 0 ]; then echo "preflight: build PASS $(( $(now) - t0 ))s"
    else echo "preflight: build FAIL $(( $(now) - t0 ))s (exit $brc; $sd/build.log)"; failed=1; fi
  fi
  for s in $run_steps; do
    log="$sd/$s.log"
    if [ $brc != 0 ]; then echo "preflight: $s SKIP (build failed)"; continue; fi
    t0=$(now)
    echo "preflight: $s start $(stamp); live log: tail -f $log"
    status_write local "$s" "$t0" "" "started"
    case "$s" in
      (memory-gate) env -u BAYAN_TEST_TIMEOUT_MS -u BAYAN_TEST_TIME_SCALE bash scripts/release/memory-gate.sh 2>&1 | stream local "$s" "$t0" "$log" ;;
      (laws) PINNED_BAYAN_REF=HEAD BAYAN_EXE="$exe" BAYAN_TEST_TIME_SCALE=3 BAYAN_TEST_TIMEOUT_MS=600000 BAYAN_LAWS_LEFT="$laws_left" \
               bash scripts/selfhost/pre-push-laws.sh 2>&1 | stream local "$s" "$t0" "$log" ;;
      (nightly-modes) PINNED_BAYAN_REF=HEAD BAYAN_EXE="$exe" bash scripts/ci/nightly-modes.sh --jobs 4 2>&1 | stream local "$s" "$t0" "$log" ;;
      (lsan) BAYAN_EXE="$exe" bash scripts/hardening/sanitize.sh --lsan 2>&1 | stream local "$s" "$t0" "$log" ;;
      (filc)
        (
          filc_cc="$(bash scripts/hardening/install-filc.sh)" || exit $?
          BAYAN_EXE="$exe" FILC_CC="$filc_cc" bash scripts/hardening/filc.sh
        ) 2>&1 | stream local "$s" "$t0" "$log" ;;
      (freeze-reexport) freeze_reexport_check 2>&1 | stream local "$s" "$t0" "$log" ;;
    esac
    rc=${PIPESTATUS[0]}
    t=$(( $(now) - t0 ))
    if [ $rc = 0 ]; then echo "preflight: $s PASS ${t}s"; else echo "preflight: $s FAIL ${t}s (exit $rc; $log)"; failed=1; fi
  done
  t=$(( $(now) - t0h ))
  if [ $failed = 0 ]; then status_write local PASS "$t0h" "$(now)" "all steps passed"; echo "preflight: local PASS ${t}s"
  else status_write local FAIL "$t0h" "$(now)" "a step failed"; echo "preflight: local FAIL ${t}s"; fi
  return $failed
}

if [ $dry = 1 ]; then
  for h in $hosts; do dry_host "$h"; done
  exit 0
fi

pids=""; hl=""
for h in $hosts; do
  case "$h" in (local) local_host & ;; (*) remote_host "$h" & ;; esac
  pids="$pids $!"; hl="$hl $h"
done
failed=0; usage=0; set -- $pids
for h in $hl; do
  rc=0; wait "$1" || rc=$?; shift
  [ $rc = 0 ] || failed=1
  [ $rc != 2 ] || usage=2
done
[ $usage = 0 ] || exit 2
exit $failed

#!/usr/bin/env bash
# The release workflow's Linux steps that ci.yml does not run, before the owner is asked to merge main and dispatch a dry run
# (they first ran in release dry run 46162921184, which failed both).
#   bash scripts/release/preflight.sh [--host wp1|local] [--dry-run]
# Steps, in order:
#   memory-gate  release.yml's memory-gate job: bash scripts/release/memory-gate.sh, without the caller's BAYAN_TEST_TIMEOUT_MS
#                and BAYAN_TEST_TIME_SCALE (the job sets neither; wp1-test.sh sets both)
#   l028-1..6    laws-nightly.yml's l028 shards, which release.yml calls: the check: line of docs/laws/028-*.md with that job's env
#                (L028_ENV below) and BAYAN_TEST_SHARD=i/6, in sequence
# Both get the zig cache of scripts/ci/env.sh, as their workflow steps do.
# --host local (default wp1) runs the steps here and prints `preflight: <step> PASS|FAIL <seconds>s` for each; a step's output is in
# tmp/release-preflight/<step>.log.
# --host wp1 runs `preflight.sh --host local` on wp1 through scripts/selfhost/wp1-test.sh (script:scripts/release/preflight.sh): the
# current branch's commit, not the working tree, so commit first. It prints the remote step lines from wp1-test.sh's record
# (tmp/<WIN_HOST, default wp1>/<sha>.script.out), then `preflight: wp1 PASS|FAIL <seconds>s`. wp1 runs Git Bash, where memory-gate.sh's
# bound blocks are pending (Windows), so it is not a Linux run of them. PREFLIGHT_WP1 replaces the wp1-test.sh command (tests).
# --dry-run prints the steps and their commands and runs nothing.
# Exit 1 when any step fails, 2 on a usage error. bash 3.2.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$root" || exit 2

host=wp1; dry=0
while [ $# -gt 0 ]; do
  case "$1" in
    (--host) [ $# -ge 2 ] || { echo "preflight: --host expects wp1 or local" >&2; exit 2; }
      case "$2" in (wp1|local) host=$2 ;; (*) echo "preflight: unknown host '$2' (wp1, local)" >&2; exit 2 ;; esac; shift 2 ;;
    (--dry-run) dry=1; shift ;;
    (*) echo "preflight: unexpected argument '$1' (--host wp1|local, --dry-run)" >&2; exit 2 ;;
  esac
done

# laws-nightly.yml's l028 step env, but BAYAN_TEST_SHARD; preflight.test.sh fails when the two differ.
L028_ENV="BAYAN_TEST_TIME_SCALE=3 BAYAN_TEST_TIMEOUT_MS=900000 BAYAN_CC_TIMEOUT_S=1800"
steps="memory-gate l028-1 l028-2 l028-3 l028-4 l028-5 l028-6"
check="$(sed -n 's/^check: //p' docs/laws/028-*.md)"
[ -n "$check" ] || { echo "preflight: no check: line in docs/laws/028-*.md" >&2; exit 2; }

# cmd <step>: the command the step runs, as one line
cmd() {
  case "$1" in
    (memory-gate) echo "env -u BAYAN_TEST_TIMEOUT_MS -u BAYAN_TEST_TIME_SCALE bash scripts/release/memory-gate.sh" ;;
    (l028-*) echo "env $L028_ENV BAYAN_TEST_SHARD=${1#l028-}/6 bash -c '$check'" ;;
  esac
}

if [ "$host" = wp1 ]; then
  br="$(git rev-parse --abbrev-ref HEAD)"
  [ "$br" != HEAD ] || { echo "preflight: --host wp1 needs a branch checked out (wp1-test.sh bundles a branch)" >&2; exit 2; }
  run="${PREFLIGHT_WP1:-bash scripts/selfhost/wp1-test.sh}"
  if [ $dry = 1 ]; then
    echo "wp1: $run $br script:scripts/release/preflight.sh --host local"
    for s in $steps; do echo "  $s: $(cmd "$s")"; done
    exit 0
  fi
  mkdir -p tmp/release-preflight; log=tmp/release-preflight/wp1.log
  rec="tmp/${WIN_HOST:-wp1}/$(git rev-parse HEAD).script.out"; rm -f "$rec"  # an earlier run's record must not stand for this one
  t0=$(date +%s)
  $run "$br" script:scripts/release/preflight.sh --host local > "$log" 2>&1; rc=$?
  t=$(( $(date +%s) - t0 ))
  [ -f "$rec" ] && grep '^preflight: ' "$rec" | grep -v '^preflight: wp1 '
  # wp1-test.sh replays a pass of the same tree from its cache without running wp1; say so
  how=""; [ -f "$rec" ] && grep -q "^cached: " "$rec" && how=" (cached: this tree passed before, wp1 not run)"
  if [ $rc = 0 ]; then echo "preflight: wp1 PASS ${t}s$how"; exit 0; fi
  echo "preflight: wp1 FAIL ${t}s (exit $rc; $log, $rec)"; exit 1
fi

if [ $dry = 1 ]; then
  for s in $steps; do echo "$s: $(cmd "$s")"; done
  exit 0
fi
. scripts/ci/env.sh
mkdir -p tmp/release-preflight
failed=0
for s in $steps; do
  log="tmp/release-preflight/$s.log"
  t0=$(date +%s)
  case "$s" in
    (memory-gate) env -u BAYAN_TEST_TIMEOUT_MS -u BAYAN_TEST_TIME_SCALE bash scripts/release/memory-gate.sh > "$log" 2>&1 ;;
    (l028-*) env $L028_ENV BAYAN_TEST_SHARD="${s#l028-}/6" bash -c "$check" > "$log" 2>&1 ;;
  esac
  rc=$?
  t=$(( $(date +%s) - t0 ))
  if [ $rc = 0 ]; then echo "preflight: $s PASS ${t}s"; else echo "preflight: $s FAIL ${t}s (exit $rc; $log)"; failed=1; fi
done
exit $failed

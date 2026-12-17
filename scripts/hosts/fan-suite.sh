#!/usr/bin/env bash
# The full scripts/test.sh suite on one commit, split over the test hosts in parallel (decision 026 item 2): each hosts.conf
# line runs run.sh --host <name> suite <its test.sh arguments>, from one bundle made here. Every host checks its environment
# first; a host that fails env-check stops only itself, and the whole run is red.
#   bash scripts/hosts/fan-suite.sh [--ref REF] [--hosts "a b"] [--clone NAME] [--keep-zig-cache]
# REF default HEAD; --hosts runs a subset of hosts.conf (a partial run never counts as a pass); NAME default warm.
# Prints per host: rc, seconds, its failed lines; logs in tmp/hosts/fan-<sha10>-<host>.log. Exit 0 only when every host passed.
# A pass over all of hosts.conf appends REF's tree to <main checkout>/tmp/pre-push/suite-passed: scripts/ci/pre-push.sh then
# skips its quick script tests for that tree (the full suite ran them) and still runs its range, freeze and static checks.
set -uo pipefail
root="$(git rev-parse --show-toplevel)" || exit 2
. "$root/scripts/hosts/lib.sh"
ref=HEAD; hosts=""; clone=warm; keep=""
while [ $# -gt 0 ]; do
  case "$1" in
    (--ref) ref=$2; shift 2 ;;
    (--hosts) hosts=$2; shift 2 ;;
    (--clone) clone=$2; shift 2 ;;
    (--keep-zig-cache) keep=--keep-zig-cache; shift ;;
    (*) echo "fan-suite: unexpected argument '$1' (--ref REF, --hosts \"a b\", --clone NAME, --keep-zig-cache)" >&2; exit 2 ;;
  esac
done
all=$(awk '$1 !~ /^#/ && NF { print $1 }' "${HOSTS_CONF:-$root/scripts/hosts/hosts.conf}" | tr '\n' ' ')
partial=1; [ -n "$hosts" ] || { hosts=$all; partial=0; }
for h in $hosts; do host_conf "$h" >/dev/null || { echo "fan-suite: '$h' is not in hosts.conf" >&2; exit 2; }; done
sha=$(git rev-parse --verify -q "$ref^{commit}") || { echo "fan-suite: unknown ref '$ref'" >&2; exit 2; }
s10=${sha:0:10}; tree=$(git rev-parse "$sha^{tree}")
mkdir -p "$root/tmp/hosts"
runref="refs/hosts/run-$$"
bundle="$root/tmp/hosts/$s10-$$.bundle"
trap 'rm -f "$bundle"; git update-ref -d "$runref" 2>/dev/null' EXIT
git update-ref "$runref" "$sha" || exit 2
git bundle create -q "$bundle" "$runref" dev 2>/dev/null || { echo "fan-suite: git bundle failed" >&2; exit 2; }
git update-ref -d "$runref"
echo "fan-suite: $s10 on $hosts$( [ $partial = 1 ] && echo '(partial)') $(date -u +%FT%TZ)"
t0=$(date +%s)
for h in $hosts; do
  conf=$(host_conf "$h") || { echo "fan-suite: '$h' is not in hosts.conf" >&2; exit 2; }
  set -- $conf; shift 4
  ( bash "$root/scripts/hosts/run.sh" --host "$h" --ref "$sha" --bundle "$bundle" --clone "$clone" $keep \
      --log "$root/tmp/hosts/fan-$s10-$h.log" suite "$@" > "$root/tmp/hosts/fan-$s10-$h.out" 2>&1
    echo $? > "$root/tmp/hosts/fan-$s10-$h.rc" ) &
done
wait
bad=0
for h in $hosts; do
  rc=$(cat "$root/tmp/hosts/fan-$s10-$h.rc" 2>/dev/null || echo 2)
  res=$(grep -a '^result ' "$root/tmp/hosts/fan-$s10-$h.log" 2>/dev/null | tail -1)
  echo "== $h rc=$rc ${res:-no result line}"
  if [ "$rc" != 0 ]; then
    bad=1
    grep -aE '^env-check: |^in-clone: |^run.sh: |^test: .* fail|^(failed|timed out) |^FAIL' "$root/tmp/hosts/fan-$s10-$h.out" | head -25
  fi
done
echo "fan-suite: $s10 wall $(( $(date +%s) - t0 ))s $([ $bad = 0 ] && echo PASS || echo FAIL)"
if [ $bad = 0 ] && [ $partial = 0 ]; then
  main="$(cd "$(git rev-parse --git-common-dir)/.." && pwd)"
  mkdir -p "$main/tmp/pre-push" && echo "$tree" >> "$main/tmp/pre-push/suite-passed"
fi
exit $bad

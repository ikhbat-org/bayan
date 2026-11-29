#!/usr/bin/env bash
# Tests scripts/release/preflight.sh: a bad argument exits 2; --dry-run lists memory-gate then l028-1..6 with the commands of
# release.yml's memory-gate step and laws-nightly.yml's l028 step (env included); --host local runs them in a scratch tree with a
# stub memory-gate.sh and check: line, one PASS/FAIL line each, exit 1 on a failing shard; --host wp1 (the default) hands
# `preflight.sh --host local` on the current branch to a stub runner (PREFLIGHT_WP1, never wp1) and prints the remote step lines
# from the record, then its own; a detached HEAD exits 2.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
p="$root/scripts/release/preflight.sh"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/preflight-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
unset ZIG_GLOBAL_CACHE_DIR WIN_HOST PREFLIGHT_WP1

for a in "--host" "--host x" "--frob"; do
  rc=0; "$BASH" "$p" $a > /dev/null 2>&1 || rc=$?
  [ $rc = 2 ] || fail "'$a' exited $rc, not 2"
done

# The listed commands are the workflows' own.
out="$("$BASH" "$p" --host local --dry-run)" || fail "--host local --dry-run failed"
[ "$(echo "$out" | cut -d: -f1 | tr '\n' ' ')" = "memory-gate l028-1 l028-2 l028-3 l028-4 l028-5 l028-6 " ] || fail "the steps are not memory-gate, l028-1..6: $out"
grep -qx '        run: bash scripts/release/memory-gate.sh' "$root/.github/workflows/release.yml" || fail "release.yml's memory-gate step no longer runs memory-gate.sh"
echo "$out" | grep -q '^memory-gate: .*bash scripts/release/memory-gate.sh$' || fail "memory-gate does not run memory-gate.sh: $out"
check="$(sed -n 's/^check: //p' "$root"/docs/laws/028-*.md)"
yml="$root/.github/workflows/laws-nightly.yml"
grep -qF 'check="$(sed -n '"'s/^check: //p'"' docs/laws/028-*.md)"' "$yml" || fail "laws-nightly.yml's l028 step no longer runs L028's check: line"
grep -qxF '        shard: [1, 2, 3, 4, 5, 6]' "$yml" && grep -qxF '          BAYAN_TEST_SHARD: ${{ matrix.shard }}/6' "$yml" || fail "laws-nightly.yml no longer runs six l028 shards"
envs="$(sed -n 's/^L028_ENV="\(.*\)"$/\1/p' "$p")"; [ -n "$envs" ] || fail "no L028_ENV in preflight.sh"
for kv in $envs; do grep -qxF "          ${kv%%=*}: ${kv#*=}" "$yml" || fail "laws-nightly.yml's l028 step has no ${kv%%=*}: ${kv#*=}"; done
n=$(sed -n '/^  l028:/,/^  [a-z]/p' "$yml" | grep -cE '^          BAYAN_[A-Z_]+: ')
[ "$n" = $(( $(echo $envs | wc -w) + 1 )) ] || fail "laws-nightly.yml's l028 step sets $n BAYAN_ variables, preflight.sh $(echo $envs | wc -w) and the shard"
for i in 1 2 3 4 5 6; do
  echo "$out" | grep -qxF "l028-$i: env $envs BAYAN_TEST_SHARD=$i/6 bash -c '$check'" || fail "l028-$i is not the check: line with the l028 env: $out"
done

# --host local in a scratch tree: stubs log their env; shard 3 fails.
f="$tmp/fake"; mkdir -p "$f/scripts/release" "$f/scripts/ci" "$f/docs/laws"
cp "$p" "$f/scripts/release/"; cp "$root/scripts/ci/env.sh" "$f/scripts/ci/"
printf '#!/bin/bash\necho "gate timeout=${BAYAN_TEST_TIMEOUT_MS-unset} scale=${BAYAN_TEST_TIME_SCALE-unset} zig=$ZIG_GLOBAL_CACHE_DIR" >> "$LOG"\n' > "$f/scripts/release/memory-gate.sh"
printf -- '---\ncheck: echo "l028 $BAYAN_TEST_SHARD $BAYAN_TEST_TIME_SCALE $BAYAN_TEST_TIMEOUT_MS $BAYAN_CC_TIMEOUT_S $ZIG_GLOBAL_CACHE_DIR" >> "$LOG"; [ "$BAYAN_TEST_SHARD" != 3/6 ]\n---\n' > "$f/docs/laws/028-x.md"
export LOG="$tmp/log"; : > "$LOG"
rc=0; out="$(BAYAN_TEST_TIMEOUT_MS=5 BAYAN_TEST_TIME_SCALE=7 "$BASH" "$f/scripts/release/preflight.sh" --host local)" || rc=$?
[ $rc = 1 ] || fail "a failing shard exited $rc, not 1: $out"
[ "$(echo "$out" | wc -l | tr -d ' ')" = 7 ] || fail "not one line per step: $out"
echo "$out" | grep -qE '^preflight: memory-gate PASS [0-9]+s$' || fail "no memory-gate PASS line: $out"
echo "$out" | grep -qE '^preflight: l028-3 FAIL [0-9]+s \(exit 1; tmp/release-preflight/l028-3.log\)$' || fail "no l028-3 FAIL line: $out"
echo "$out" | grep -qE '^preflight: l028-6 PASS [0-9]+s$' || fail "a failing shard stopped the later ones: $out"
z="$f/tmp/zig-global"
grep -qxF "gate timeout=unset scale=unset zig=$z" "$LOG" || fail "memory-gate.sh got the caller's timeout or scale, or not env.sh's cache: $(cat "$LOG")"
for i in 1 2 3 4 5 6; do grep -qxF "l028 $i/6 3 900000 1800 $z" "$LOG" || fail "shard $i/6 did not run with the l028 env and env.sh's cache: $(cat "$LOG")"; done

# --host wp1 with a stub runner on a git branch in the scratch tree.
(cd "$f" && git init -q -b rel && git config user.email t@t && git config user.name t && printf 'tmp/\n' > .gitignore && git add -A && git commit -qm "test: fixture")
sha="$(git -C "$f" rev-parse HEAD)"
printf '#!/bin/bash\necho "$*" > "$LOG.args"\nmkdir -p tmp/wp1; printf "sha: x\\npreflight: memory-gate PASS 3s\\npreflight: l028-1 FAIL 4s\\nexit $RC\\n" > "tmp/wp1/%s.script.out"\nexit $RC\n' "$sha" > "$tmp/runner"
chmod +x "$tmp/runner"
out="$(cd "$f" && PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --dry-run)" || fail "--dry-run (wp1) failed"
[ "$(echo "$out" | head -1)" = "wp1: $tmp/runner rel script:scripts/release/preflight.sh --host local" ] || fail "the wp1 dry run does not name the runner call: $out"
[ ! -e "$LOG.args" ] || fail "--dry-run called the runner"
rc=0; out="$(cd "$f" && RC=0 PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh)" || rc=$?
[ $rc = 0 ] && [ "$(cat "$LOG.args")" = "rel script:scripts/release/preflight.sh --host local" ] || fail "the default host did not hand preflight.sh --host local to the runner (exit $rc): $(cat "$LOG.args" 2>/dev/null)"
[ "$(echo "$out" | sed -n 1,2p)" = "$(printf 'preflight: memory-gate PASS 3s\npreflight: l028-1 FAIL 4s')" ] || fail "the remote step lines were not printed: $out"
echo "$out" | sed -n 3p | grep -qE '^preflight: wp1 PASS [0-9]+s$' || fail "no wp1 PASS line: $out"
printf '#!/bin/bash\nmkdir -p tmp/wp1; printf "cached: c\\nsha: x\\npreflight: memory-gate PASS 3s\\nexit 0\\n" > "tmp/wp1/%s.script.out"\n' "$sha" > "$tmp/cached"; chmod +x "$tmp/cached"
out="$(cd "$f" && PREFLIGHT_WP1="$tmp/cached" "$BASH" scripts/release/preflight.sh)" || fail "a cached pass failed: $out"
echo "$out" | grep -qE '^preflight: wp1 PASS [0-9]+s \(cached: ' || fail "a cached pass was not marked cached: $out"
rc=0; out="$(cd "$f" && RC=1 PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --host wp1)" || rc=$?
[ $rc = 1 ] && echo "$out" | grep -qE '^preflight: wp1 FAIL [0-9]+s \(exit 1; ' || fail "a failing runner did not exit 1 with a FAIL line (exit $rc): $out"
git -C "$f" checkout -q --detach
rc=0; (cd "$f" && PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh > /dev/null 2>&1) || rc=$?
[ $rc = 2 ] || fail "a detached HEAD exited $rc, not 2"
echo "preflight.test: ok"

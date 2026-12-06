#!/usr/bin/env bash
# Tests scripts/release/preflight.sh: a bad argument exits 2; --dry-run lists memory-gate alone with the command of
# release.yml's memory-gate step; --host local runs it in a scratch tree with a stub memory-gate.sh, one PASS/FAIL line, exit 1 on
# a failing gate; --host wp1 (the default) hands
# `preflight.sh --host local` on the current branch to a stub runner (PREFLIGHT_WP1, never wp1) and prints the remote step lines
# from the record, then its own; a detached HEAD exits 2.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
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
[ "$(echo "$out" | cut -d: -f1 | tr '\n' ' ')" = "memory-gate " ] || fail "the steps are not memory-gate alone: $out"
grep -qx '        run: bash scripts/release/memory-gate.sh' "$root/.github/workflows/release.yml" || fail "release.yml's memory-gate step no longer runs memory-gate.sh"
grep -q '^memory-gate: .*bash scripts/release/memory-gate.sh$' <<<"$out" || fail "memory-gate does not run memory-gate.sh: $out"

# --host local in a scratch tree: the stub logs its env, then fails when FAIL_GATE is set.
f="$tmp/fake"; mkdir -p "$f/scripts/release" "$f/scripts/ci"
cp "$p" "$f/scripts/release/"; cp "$root/scripts/ci/env.sh" "$f/scripts/ci/"
printf '#!/bin/bash\necho "gate timeout=${BAYAN_TEST_TIMEOUT_MS-unset} scale=${BAYAN_TEST_TIME_SCALE-unset} zig=$ZIG_GLOBAL_CACHE_DIR" >> "$LOG"\n[ -z "${FAIL_GATE:-}" ]\n' > "$f/scripts/release/memory-gate.sh"
export LOG="$tmp/log"; : > "$LOG"
out="$(BAYAN_TEST_TIMEOUT_MS=5 BAYAN_TEST_TIME_SCALE=7 "$BASH" "$f/scripts/release/preflight.sh" --host local)" || fail "a passing gate failed: $out"
[ "$(echo "$out" | wc -l | tr -d ' ')" = 1 ] || fail "not one line: $out"
grep -qE '^preflight: memory-gate PASS [0-9]+s$' <<<"$out" || fail "no memory-gate PASS line: $out"
z="$f/tmp/zig-global"
grep -qxF "gate timeout=unset scale=unset zig=$z" "$LOG" || fail "memory-gate.sh got the caller's timeout or scale, or not env.sh's cache: $(cat "$LOG")"
rc=0; out="$(FAIL_GATE=1 "$BASH" "$f/scripts/release/preflight.sh" --host local)" || rc=$?
[ $rc = 1 ] || fail "a failing gate exited $rc, not 1: $out"
grep -qE '^preflight: memory-gate FAIL [0-9]+s \(exit 1; tmp/release-preflight/memory-gate.log\)$' <<<"$out" || fail "no memory-gate FAIL line: $out"

# --host wp1 with a stub runner on a git branch in the scratch tree.
(cd "$f" && git init -q -b rel && printf 'tmp/\n' > .gitignore && git add -A && git commit -qm "test: fixture")
sha="$(git -C "$f" rev-parse HEAD)"
printf '#!/bin/bash\necho "$*" > "$LOG.args"\nmkdir -p tmp/wp1; printf "sha: x\\npreflight: memory-gate FAIL 4s\\nexit $RC\\n" > "tmp/wp1/%s.script.out"\nexit $RC\n' "$sha" > "$tmp/runner"
chmod +x "$tmp/runner"
out="$(cd "$f" && PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --dry-run)" || fail "--dry-run (wp1) failed"
[ "$(echo "$out" | head -1)" = "wp1: $tmp/runner rel script:scripts/release/preflight.sh --host local" ] || fail "the wp1 dry run does not name the runner call: $out"
[ ! -e "$LOG.args" ] || fail "--dry-run called the runner"
rc=0; out="$(cd "$f" && RC=0 PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh)" || rc=$?
[ $rc = 0 ] && [ "$(cat "$LOG.args")" = "rel script:scripts/release/preflight.sh --host local" ] || fail "the default host did not hand preflight.sh --host local to the runner (exit $rc): $(cat "$LOG.args" 2>/dev/null)"
[ "$(echo "$out" | sed -n 1p)" = "$(printf 'preflight: memory-gate FAIL 4s')" ] || fail "the remote step lines were not printed: $out"
sed -n 2p <<<"$out" | grep -E '^preflight: wp1 PASS [0-9]+s$' >/dev/null || fail "no wp1 PASS line: $out"
printf '#!/bin/bash\nmkdir -p tmp/wp1; printf "cached: c\\nsha: x\\npreflight: memory-gate PASS 3s\\nexit 0\\n" > "tmp/wp1/%s.script.out"\n' "$sha" > "$tmp/cached"; chmod +x "$tmp/cached"
out="$(cd "$f" && PREFLIGHT_WP1="$tmp/cached" "$BASH" scripts/release/preflight.sh)" || fail "a cached pass failed: $out"
grep -qE '^preflight: wp1 PASS [0-9]+s \(cached: ' <<<"$out" || fail "a cached pass was not marked cached: $out"
rc=0; out="$(cd "$f" && RC=1 PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --host wp1)" || rc=$?
[ $rc = 1 ] && grep -qE '^preflight: wp1 FAIL [0-9]+s \(exit 1; ' <<<"$out" || fail "a failing runner did not exit 1 with a FAIL line (exit $rc): $out"
git -C "$f" checkout -q --detach
rc=0; (cd "$f" && PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh > /dev/null 2>&1) || rc=$?
[ $rc = 2 ] || fail "a detached HEAD exited $rc, not 2"
echo "preflight.test: ok"

#!/usr/bin/env bash
# Refuses a range whose last compiler change came after its last bootstrap/ regeneration, in seconds and with no build.
#   scripts/ci/bootstrap-fresh.sh <base> <sha>
# The rule is land.sh's (012 T6): a change under src/ or runtime/ (src/tests and runtime/tests excepted) regenerates
# bootstrap/bayan.c. A merge made by hand skips land.sh, so CI's Bootstrap check failed on dev 205e5262f (run 46192400472);
# scripts/ci/pre-push.sh runs this before the push. It checks the order of commits only; bootstrap-check.sh checks the C.
# Exit 0 fresh (or no compiler change in <base>..<sha>), 1 stale (names both commits), 2 usage.
set -uo pipefail
[ $# = 2 ] || { echo "usage: scripts/ci/bootstrap-fresh.sh <base> <sha>" >&2; exit 2; }
base="$(git rev-parse --verify -q "$1^{commit}")" || { echo "bootstrap-fresh: unknown commit '$1'" >&2; exit 2; }
sha="$(git rev-parse --verify -q "$2^{commit}")" || { echo "bootstrap-fresh: unknown commit '$2'" >&2; exit 2; }
src="$(git log -1 --format=%H "$base..$sha" -- src/ runtime/ ':!src/tests' ':!runtime/tests')"
[ -n "$src" ] || exit 0
boot="$(git log -1 --format=%H "$base..$sha" -- bootstrap/bayan.c)"
if [ -n "$boot" ] && git merge-base --is-ancestor "$src" "$boot"; then exit 0; fi
echo "bootstrap-fresh: FAIL ${src:0:10} changes src/ or runtime/ and no later commit in ${base:0:10}..${sha:0:10} regenerates bootstrap/bayan.c" >&2
echo "  land the branch with scripts/selfhost/land.sh, or regenerate bootstrap/ as it does and commit the result" >&2
exit 1

#!/usr/bin/env bash
# Refuses a range whose last compiler change came after its last bootstrap/ regeneration, in seconds and with no build.
#   scripts/ci/bootstrap-fresh.sh <base> <sha>
# The rule is land.sh's (012 T6): a change under src/ or runtime/ (src/tests, runtime/tests and *.test.byn excepted) regenerates
# bootstrap/. A merge made by hand skips land.sh, so CI's Bootstrap check failed on dev 205e5262f (run 46192400472);
# scripts/ci/pre-push.sh runs this before the push. It checks the order of commits only; bootstrap-check.sh checks the C.
# Exit 0 fresh (or no compiler change in <base>..<sha>), 1 stale (names both commits), 2 usage.
set -uo pipefail
[ $# = 2 ] || { echo "usage: scripts/ci/bootstrap-fresh.sh <base> <sha>" >&2; exit 2; }
base="$(git rev-parse --verify -q "$1^{commit}")" || { echo "bootstrap-fresh: unknown commit '$1'" >&2; exit 2; }
sha="$(git rev-parse --verify -q "$2^{commit}")" || { echo "bootstrap-fresh: unknown commit '$2'" >&2; exit 2; }
# a regeneration is any commit to bootstrap/: land.sh copies the runtime there too, and commits no bayan.c when the emitted C
# is unchanged (f81a9bd2a); *.test.byn files are not built into the driver.
spec=(src/ runtime/ ":!src/tests" ":!runtime/tests" ":(exclude,glob)**/*.test.byn")
# the newest regeneration is enough: a merge joining two regenerated lines changes bootstrap/ itself
boot="$(git rev-list -1 "$base..$sha" -- bootstrap/)"
# a regeneration whose C and runtime copies came out byte-identical (a change to test blocks in a non-.test.byn file) has
# nothing to commit under bootstrap/; a commit carrying the trailer `Bootstrap-unchanged: <sha>` stands for it, and covers
# only its own ancestors, as a bootstrap/ commit does (land.sh writes it; by hand, only after regenerating as land.sh does
# and finding no diff). The named sha must be a commit the trailer commit descends from, or the trailer is ignored; every
# valid trailer counts, so a later invalid one does not hide an earlier valid one.
trailer=""
for c in $(git rev-list -E --grep='^Bootstrap-unchanged: [0-9a-f]{7,40}$' "$base..$sha"); do
  named="$(git log -1 --format=%B "$c" | sed -nE 's/^Bootstrap-unchanged: ([0-9a-f]{7,40})$/\1/p' | head -n 1)"
  ! git merge-base --is-ancestor "$named" "$c" 2>/dev/null || trailer="$trailer $c"
done
# the base stays excluded even with a regeneration in range: a merge can bring in a regeneration the base does not descend
# from, and the base's own ancestors were checked when it was published
src="$(git rev-list -1 "$sha" --not "$base" $boot $trailer -- "${spec[@]}")"
[ -n "$src" ] || exit 0
echo "bootstrap-fresh: FAIL ${src:0:10} changes src/ or runtime/ and no later commit in ${base:0:10}..${sha:0:10} regenerates bootstrap/" >&2
echo "  land the branch with scripts/selfhost/land.sh, or regenerate bootstrap/ as it does and commit the result" >&2
exit 1

#!/usr/bin/env bash
# Commits the `bar` rows a failed result-cache nightly printed (spec 020 R15, R27, T15) to scripts/selfhost/result-cache.tsv on
# dev and pushes them, so each part is barred on every host once dev has the row (R8: the lists' digest is in every key).
# Usage: result-cache-bar.sh <rows file> [remote] [branch]   (default origin dev; run from the checkout's top, git identity set)
# The rows file holds lines as result-cache.byn prints them, `bar<TAB><part><TAB><reason>`; other lines are ignored, so a whole
# log can be passed. A row already in the lists file (the exact line) is skipped, so a night that fails again on the same read
# adds nothing. The rows are appended to the branch's tip and committed as `chore(result-cache): bar <part>[, <part>...]`,
# the lists file alone whatever else the work tree holds, then pushed. A refused push (dev moved, protection) is retried once
# after a fetch and a rebase onto the branch's new tip; a second refusal or a rebase that stops prints the rows for a human
# to commit (owner 2026-11-28, spec open question 1 (a)).
# Exit 0 pushed or nothing new, 1 refused twice (rows printed), 2 usage or git error.
set -uo pipefail
lists=scripts/selfhost/result-cache.tsv
[ $# -ge 1 ] && [ $# -le 3 ] || { echo "usage: result-cache-bar.sh <rows file> [remote] [branch]" >&2; exit 2; }
rows=$1; remote=${2:-origin}; branch=${3:-dev}
[ -r "$rows" ] || { echo "result-cache-bar: cannot read $rows" >&2; exit 2; }
want=$(grep -E $'^bar\t[^\t]+\t[^\t]+$' "$rows" | awk '!seen[$0]++')
[ -n "$want" ] || { echo "result-cache-bar: no bar rows in $rows"; exit 0; }
git fetch -q "$remote" "$branch" && git checkout -q --detach FETCH_HEAD \
  || { echo "result-cache-bar: cannot check out $branch from $remote" >&2; exit 2; }
[ -f "$lists" ] || { echo "result-cache-bar: $branch has no $lists" >&2; exit 2; }
new=$(printf '%s\n' "$want" | awk -v f="$lists" 'BEGIN { while ((getline l < f) > 0) have[l] = 1 } !have[$0]')
if [ -z "$new" ]; then
  echo "result-cache-bar: every row is already in $lists on $branch:"; printf '%s\n' "$want"; exit 0
fi
parts=$(printf '%s\n' "$new" | cut -f2 | awk '!seen[$0]++' | paste -sd , - | sed 's/,/, /g')
[ -z "$(tail -c 1 "$lists")" ] || echo >> "$lists"
printf '%s\n' "$new" >> "$lists"
git commit -q -m "chore(result-cache): bar $parts" -- "$lists" || { echo "result-cache-bar: cannot commit $lists" >&2; exit 2; }
echo "result-cache-bar: committed to $branch:"; printf '%s\n' "$new"
git push -q "$remote" "HEAD:refs/heads/$branch" && { echo "result-cache-bar: pushed $(git rev-parse --short HEAD) to $branch"; exit 0; }
echo "result-cache-bar: the push was refused; rebasing onto $branch's tip and retrying once"
if git fetch -q "$remote" "$branch" && git rebase -q FETCH_HEAD && git push -q "$remote" "HEAD:refs/heads/$branch"; then
  echo "result-cache-bar: pushed $(git rev-parse --short HEAD) to $branch"; exit 0
fi
git rebase --abort > /dev/null 2>&1
echo "result-cache-bar: the push was refused twice; add these rows to $lists on $branch by hand:"
printf '%s\n' "$new"
exit 1

#!/usr/bin/env bash
# Commits the `bar` rows a failed result-cache nightly printed (spec 020 R15, R27, T15) to scripts/selfhost/result-cache.tsv on
# dev's tip and opens a pull request for them, so each part is barred on every host once the owner merges it (R8: the lists'
# digest is in every key). It never pushes to the target branch itself.
# Usage: result-cache-bar.sh <rows file> [remote] [branch]   (default origin dev; run from the checkout's top, git identity set)
# The rows file holds lines as result-cache.byn prints them, `bar<TAB><part><TAB><reason>`; other lines are ignored, so a whole
# log can be passed. One row bars a part, so at most one row is added per part: the first reason printed for it, followed by
# ` (and N more; nightly run $GITHUB_RUN_ID)` when N more distinct rows were printed (` (and N more)` when it is unset). A part
# that already has any `bar` row in the lists file adds nothing and is named as already barred, so a night that fails again
# adds nothing. The rows are appended to the branch's tip and committed as `chore(result-cache): bar <part>[, <part>...]`,
# the lists file alone whatever else the work tree holds, then sent to a new branch `result-cache/bar-<id>-<attempt>` (<id> is
# $GITHUB_RUN_ID, else a UTC timestamp; <attempt> is $GITHUB_RUN_ATTEMPT, else 1) and opened as a pull request against the branch with `gh pr create` (title the commit
# subject, body the rows and the run id). A failed send or `gh pr create` prints the rows for a human to commit (owner
# 2026-11-28, spec open question 1 (a); dev changes only through a pull request the owner merges).
# With GH_TOKEN and GITHUB_SERVER_URL set, git gets the token as a URL-scoped http.<server>/.extraheader in this process only.
# Exit 0 PR opened or nothing new, 1 the push or `gh pr create` failed (rows printed), 2 usage or git error.
set -uo pipefail
lists=scripts/selfhost/result-cache.tsv
[ $# -ge 1 ] && [ $# -le 3 ] || { echo "usage: result-cache-bar.sh <rows file> [remote] [branch]" >&2; exit 2; }
rows=$1; remote=${2:-origin}; branch=${3:-dev}
[ -r "$rows" ] || { echo "result-cache-bar: cannot read $rows" >&2; exit 2; }
if [ -n "${GH_TOKEN:-}" ] && [ -n "${GITHUB_SERVER_URL:-}" ]; then
  auth=$(printf 'x-access-token:%s' "$GH_TOKEN" | base64 | tr -d '\n')
  # a workflow command only inside Actions: run by hand it would print the auth header
  [ "${GITHUB_ACTIONS:-}" != true ] || echo "::add-mask::$auth"
  n=${GIT_CONFIG_COUNT:-0}
  export "GIT_CONFIG_KEY_$n=http.$GITHUB_SERVER_URL/.extraheader" "GIT_CONFIG_VALUE_$n=AUTHORIZATION: basic $auth" GIT_CONFIG_COUNT=$((n + 1))
fi
want=$(grep -E $'^bar\t[^\t]+\t[^\t]+$' "$rows" | awk '!seen[$0]++')
[ -n "$want" ] || { echo "result-cache-bar: no bar rows in $rows"; exit 0; }
git fetch -q "$remote" "$branch" && git checkout -q --detach FETCH_HEAD \
  || { echo "result-cache-bar: cannot check out $branch from $remote" >&2; exit 2; }
[ -f "$lists" ] || { echo "result-cache-bar: $branch has no $lists" >&2; exit 2; }
new=$(printf '%s\n' "$want" | awk -F'\t' -v f="$lists" -v id="${GITHUB_RUN_ID:-}" '
  BEGIN { while ((getline l < f) > 0) { split(l, c, "\t"); if (c[1] == "bar") have[c[2]] = 1 } }
  !($2 in have) { if (!($2 in n)) { order[++k] = $2; first[$2] = $0 } n[$2]++ }
  END { for (i = 1; i <= k; i++) { p = order[i]; r = first[p]
    if (n[p] > 1) r = r " (and " n[p] - 1 " more" (id != "" ? "; nightly run " id : "") ")"
    print r } }')
barred=$(printf '%s\n' "$want" | awk -F'\t' -v f="$lists" 'BEGIN { while ((getline l < f) > 0) { split(l, c, "\t"); if (c[1] == "bar") have[c[2]] = 1 } } ($2 in have) && !seen[$2]++ { print $2 }' | paste -sd , - | sed 's/,/, /g')
[ -z "$barred" ] || echo "result-cache-bar: already barred in $lists on $branch: $barred"
# gh asks the repository of $remote (host/owner/name from its URL; a local path keeps gh's default), past gh's 30-row default
ghrepo=()
url=$(git config --get "remote.$remote.url") || url=""  # as configured, before any insteadOf
if [[ $url =~ ^([a-z]+://)?([^@/]+@)?([^/:]*\.[^/:]*)[:/]+([^/]+)/([^/]+)$ ]]; then
  ghrepo=(--repo "${BASH_REMATCH[3]}/${BASH_REMATCH[4]}/${BASH_REMATCH[5]%.git}")
fi
if [ -n "$new" ]; then
  if heads=$(gh pr list ${ghrepo[@]+"${ghrepo[@]}"} --state open --base "$branch" --limit 1000 --json headRefName --jq ".[].headRefName"); then
    for h in $(printf "%s\n" "$heads" | grep "^result-cache/bar-"); do
      git fetch -q "$remote" "$h" 2>/dev/null || continue
      hit=$(printf "%s\n" "$new" | cut -f2 | grep -Fxf <(git show "FETCH_HEAD:$lists" 2>/dev/null | awk -F"\t" "\$1 == \"bar\" { print \$2 }"))
      [ -n "$hit" ] || continue
      echo "result-cache-bar: already proposed in the open pull request from $h: $(printf "%s\n" "$hit" | paste -sd , - | sed "s/,/, /g")"
      new=$(printf "%s\n" "$new" | grep -vFf <(printf "bar\t%s\t\n" $hit))
    done
  else
    echo "result-cache-bar: warning: cannot list the open pull requests; checking $branch only" >&2
  fi
fi
[ -n "$new" ] || exit 0
parts=$(printf '%s\n' "$new" | cut -f2 | awk '!seen[$0]++' | paste -sd , - | sed 's/,/, /g')
[ -z "$(tail -c 1 "$lists")" ] || echo >> "$lists"
printf '%s\n' "$new" >> "$lists"
git commit -q -m "chore(result-cache): bar $parts" -- "$lists" || { echo "result-cache-bar: cannot commit $lists" >&2; exit 2; }
echo "result-cache-bar: committed to $branch:"; printf '%s\n' "$new"
id=${GITHUB_RUN_ID:-$(date -u +%Y%m%d%H%M%S)}; pr=result-cache/bar-$id-${GITHUB_RUN_ATTEMPT:-1}
body=$(printf 'Bar rows from the result-cache nightly (run %s):\n\n%s\n' "${GITHUB_RUN_ID:-none}" "$new")
if git push -q "$remote" "HEAD:refs/heads/$pr"; then
  if gh pr create ${ghrepo[@]+"${ghrepo[@]}"} --base "$branch" --head "$pr" --title "$(git log -1 --format=%s)" --body "$body"; then
    echo "result-cache-bar: opened a pull request from $pr to $branch"; exit 0
  fi
  echo "result-cache-bar: the pull request failed; the rows are on $remote/$pr; open a PR from it or add them by hand:"
else
  echo "result-cache-bar: the push failed; add these rows to $lists on $branch by hand:"
fi
printf '%s\n' "$new"
exit 1

#!/usr/bin/env bash
# Tests scripts/ci/result-cache-bar.sh in a scratch repo under tmp/ with a local bare repo as origin, whose pre-receive hook
# refuses a push while $t/refuse holds a count above 0 (each refusal takes one off; "always" refuses every push) and, when
# $t/move names a commit, first moves dev to it, so a retry without a rebase is refused as not a fast-forward.
# One row bars a part: the first row printed for it, with ` (and N more; nightly run <id>)` for N more; a part with a bar row
# already adds nothing. The rows of a log are appended to scripts/selfhost/result-cache.tsv on dev's tip, and committed alone (another
# modified file is left out) as `chore(result-cache): bar <parts>`; rows already there add no commit; a log with no bar row
# commits nothing; a push refused once is retried after a rebase and lands; refused twice it prints the rows for a human,
# exit 1; a usage error exits 2.
set -euo pipefail
unset GITHUB_RUN_ID  # CI exports it; cases that want a run id set it per call
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/result-cache-bar-test"; rm -rf "$t"; mkdir -p "$t/repo/scripts/selfhost" "$t/repo/scripts/ci"; cd "$t/repo"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null
git init -q --bare "$t/origin.git"
git -C "$t/origin.git" config core.hooksPath hooks
printf '#!/bin/sh\nn=$(cat "%s/refuse" 2>/dev/null || echo 0)\n[ "$n" = always ] && exit 1\n[ "$n" -gt 0 ] 2>/dev/null || exit 0\necho $((n - 1)) > "%s/refuse"\n[ -f "%s/move" ] && env -u GIT_QUARANTINE_PATH git update-ref refs/heads/dev "$(cat "%s/move")" && rm -f "%s/move"\nexit 1\n' "$t" "$t" "$t" "$t" "$t" > "$t/origin.git/hooks/pre-receive"
chmod +x "$t/origin.git/hooks/pre-receive"
git init -q -b dev .
printf 'env\tPATH\tthe part finds its programs through it\n' > scripts/selfhost/result-cache.tsv
echo other > other.txt
cp "$root/scripts/ci/result-cache-bar.sh" scripts/ci/
git add -A; git commit -qm "chore: base"
git remote add origin "$t/origin.git"; git push -q origin dev
bar=scripts/ci/result-cache-bar.sh
tip() { git ls-remote origin refs/heads/dev | cut -f1; }

printf 'verify golden: ...\nUNDECLARED: golden docs/notes.md read\nbar\tgolden\tread docs/notes.md outside the declared inputs\nSOUNDNESS: bayan 1f2e: the cache would have reused it and the run ended fail\nbar\tbayan\tthe cache would have reused entry 1f2e for a run that ended fail\nbar\tgolden\tread docs/notes.md outside the declared inputs\n' > "$t/log"
echo changed > other.txt
base=$(tip)
out="$(bash $bar "$t/log")" || fail "a log with bar rows exited non-zero: $out"
[ "$(tip)" != "$base" ] || fail "nothing was pushed: $out"
[ "$(git -C "$t/origin.git" log -1 --format=%s dev)" = "chore(result-cache): bar golden, bayan" ] || fail "the commit message is $(git -C "$t/origin.git" log -1 --format=%s dev)"
[ "$(git -C "$t/origin.git" diff --name-only "$base" dev)" = scripts/selfhost/result-cache.tsv ] || fail "the commit holds more than the lists file: $(git -C "$t/origin.git" diff --name-only "$base" dev)"
[ "$(git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | grep -c $'^bar\tgolden\t')" = 1 ] || fail "the golden row is not there exactly once"
git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | grep -qx $'bar\tbayan\tthe cache would have reused entry 1f2e for a run that ended fail' || fail "the bayan row is missing"
[ "$(git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | wc -l | tr -d ' ')" = 3 ] || fail "the lists file is not its row plus the two bar rows"
[ "$(cat other.txt)" = changed ] || fail "the other modified file was touched"
echo other > other.txt

base=$(tip)
out="$(bash $bar "$t/log")" || fail "rows already there exited non-zero: $out"
[ "$(tip)" = "$base" ] || fail "rows already there made a commit"
grep -q 'already barred.*golden, bayan' <<< "$out" || fail "rows already there said: $out"

printf 'bar\tscripts\tfirst reason\nbar\tscripts\tsecond reason\nbar\tscripts\tthird reason\nbar\tscripts\tfirst reason\n' > "$t/many"
base=$(tip)
out="$(GITHUB_RUN_ID=7 bash $bar "$t/many")" || fail "three rows for one part exited non-zero: $out"
[ "$(git -C "$t/origin.git" diff "$base" dev | grep -c $'^+bar\t')" = 1 ] || fail "three rows for one part did not add exactly one row"
git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | grep -qxF $'bar\tscripts\tfirst reason (and 2 more; nightly run 7)' || fail "the capped row is not 'first reason (and 2 more; nightly run 7)'"

printf 'bar\tsingle\tonly reason\n' > "$t/single"
out="$(GITHUB_RUN_ID=7 bash $bar "$t/single")" || fail "one row exited non-zero: $out"
git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | grep -qxF $'bar\tsingle\tonly reason' || fail "a single row got a suffix or is missing"

printf 'bar\tscripts\tanother reason\n' > "$t/barred"
base=$(tip)
out="$(bash $bar "$t/barred")" || fail "a barred part exited non-zero: $out"
[ "$(tip)" = "$base" ] || fail "a part already barred made a commit"
grep -q 'already barred.*scripts' <<< "$out" || fail "a part already barred said: $out"

printf 'bar\talpha\ta1\nbar\tbeta\tb1\nbar\talpha\ta2\n' > "$t/two"
out="$(bash $bar "$t/two")" || fail "two parts exited non-zero: $out"
[ "$(git -C "$t/origin.git" log -1 --format=%s dev)" = "chore(result-cache): bar alpha, beta" ] || fail "two parts: the commit message is $(git -C "$t/origin.git" log -1 --format=%s dev)"
git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | grep -qxF $'bar\talpha\ta1 (and 1 more)' || fail "two parts: the alpha row is wrong"
git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | grep -qxF $'bar\tbeta\tb1' || fail "two parts: the beta row is wrong"

printf 'verify golden: 3 reads, every read declared\n' > "$t/clean"
base=$(tip)
out="$(bash $bar "$t/clean")" || fail "a log with no bar row exited non-zero"
[ "$(tip)" = "$base" ] || fail "a log with no bar row made a commit"

printf 'bar\truntime\tread /etc/x outside the declared inputs\n' > "$t/once"
git clone -q -b dev "$t/origin.git" "$t/other"
(cd "$t/other" && echo moved > moved.txt && git add moved.txt && git commit -qm "chore: dev moved" && git push -q origin HEAD:refs/heads/moved)
git ls-remote origin refs/heads/moved | cut -f1 > "$t/move"; moved=$(cat "$t/move")
echo 1 > "$t/refuse"
out="$(bash $bar "$t/once" 2>&1)" || fail "a push refused once was not retried: $out"
grep -q 'retrying once' <<< "$out" || fail "no retry said: $out"
[ "$(git -C "$t/origin.git" rev-parse dev^)" = "$moved" ] || fail "the retry was not rebased onto dev's new tip"
git -C "$t/origin.git" show dev:scripts/selfhost/result-cache.tsv | grep -qx $'bar\truntime\tread /etc/x outside the declared inputs' || fail "the retried row did not land"

printf 'bar\tparity\tused the network (AF_INET)\n' > "$t/twice"
echo always > "$t/refuse"; base=$(tip); rc=0
out="$(bash $bar "$t/twice" 2>&1)" || rc=$?
[ $rc = 1 ] || fail "refused twice exited $rc: $out"
[ "$(tip)" = "$base" ] || fail "refused twice still moved dev"
sed -n '/by hand/,$p' <<< "$out" | grep -qx $'bar\tparity\tused the network (AF_INET)' || fail "refused twice did not print the row for a human: $out"
rm -f "$t/refuse"

rc=0; bash $bar > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "no argument exited $rc, not 2"
rc=0; bash $bar "$t/missing" > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "an unreadable rows file exited $rc, not 2"
cd "$root"; rm -rf "$t"
echo "result-cache-bar tests passed"

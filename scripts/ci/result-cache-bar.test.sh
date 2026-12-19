#!/usr/bin/env bash
# Tests scripts/ci/result-cache-bar.sh in a scratch repo under tmp/ with a local bare repo as origin and a `gh` stub on PATH that
# records its argv in $t/gh.log (and fails while $t/ghfail exists). One row bars a part: the first row printed for it, with
# ` (and N more; nightly run <id>)` for N more; a part with a bar row already adds nothing. The rows of a log are appended to
# scripts/selfhost/result-cache.tsv on dev's tip, committed alone (another modified file is left out) as
# `chore(result-cache): bar <parts>` and sent to the branch result-cache/bar-<id> (the run id, else a UTC timestamp) while dev
# on the remote stays where it was; `gh pr create --base dev --head result-cache/bar-<id>` is called; the owner's merge is
# simulated by moving dev to that branch. Rows already on dev add no commit, no push and no gh call; a log with no bar row
# does nothing; a failing gh exits 1 and prints the rows for a human; a usage error exits 2.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
unset GITHUB_RUN_ID GITHUB_RUN_ATTEMPT  # CI exports them; cases that want them set them per call
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/result-cache-bar-test"; rm -rf "$t"; mkdir -p "$t/repo/scripts/selfhost" "$t/repo/scripts/ci" "$t/bin"; cd "$t/repo"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
# a caller's GIT_CONFIG_KEY_n/VALUE_n past the count set here would show in the stub's env dump
for v in $(env | sed -n 's/^\(GIT_CONFIG_[A-Z]*_*[0-9]*\)=.*/\1/p'); do unset "$v"; done
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null
cat > "$t/bin/gh" <<STUB
#!/bin/sh
echo "\$*" >> "$t/gh.log"
env | grep ^GIT_CONFIG | sort > "$t/genv"
if [ "\$1 \$2" = "pr list" ]; then [ ! -f "$t/listfail" ] || exit 1; cat "$t/prlist" 2>/dev/null; exit 0; fi
[ ! -f "$t/ghfail" ] || exit 1
STUB

chmod +x "$t/bin/gh"; export PATH="$t/bin:$PATH"
git init -q --bare "$t/origin.git"
git init -q -b dev .
printf 'env\tPATH\tthe part finds its programs through it\n' > scripts/selfhost/result-cache.tsv
echo other > other.txt
cp "$root/scripts/ci/result-cache-bar.sh" scripts/ci/
git add -A; git commit -qm "chore: base"
git remote add origin "$t/origin.git"; git push -q origin dev
bar=scripts/ci/result-cache-bar.sh
tip() { git -C "$t/origin.git" rev-parse dev; }
lists() { git -C "$t/origin.git" show "$1:scripts/selfhost/result-cache.tsv"; }
merge() { git -C "$t/origin.git" update-ref refs/heads/dev "refs/heads/result-cache/bar-$1-1"; }  # the owner merges the PR
branches() { git -C "$t/origin.git" for-each-ref --format='%(refname)' | paste -sd ' ' -; }

printf 'verify golden: ...\nUNDECLARED: golden docs/notes.md read\nbar\tgolden\tread docs/notes.md outside the declared inputs\nSOUNDNESS: bayan 1f2e: the cache would have reused it and the run ended fail\nbar\tbayan\tthe cache would have reused entry 1f2e for a run that ended fail\nbar\tgolden\tread docs/notes.md outside the declared inputs\n' > "$t/log"
echo changed > other.txt
base=$(tip); b=result-cache/bar-11-1
out="$(GITHUB_RUN_ID=11 bash $bar "$t/log")" || fail "a log with bar rows exited non-zero: $out"
[ "$(tip)" = "$base" ] || fail "dev on the remote moved: $out"
[ "$(branches)" = "refs/heads/dev refs/heads/$b" ] || fail "the remote refs are $(branches), not dev and $b"
[ "$(git -C "$t/origin.git" log -1 --format=%s "$b")" = "chore(result-cache): bar golden, bayan" ] || fail "the commit message is $(git -C "$t/origin.git" log -1 --format=%s "$b")"
[ "$(git -C "$t/origin.git" rev-parse "$b^")" = "$base" ] || fail "the commit is not on dev's tip"
[ "$(git -C "$t/origin.git" diff --name-only "$base" "$b")" = scripts/selfhost/result-cache.tsv ] || fail "the commit holds more than the lists file: $(git -C "$t/origin.git" diff --name-only "$base" "$b")"
[ "$(lists "$b" | grep -c $'^bar\tgolden\t')" = 1 ] || fail "the golden row is not there exactly once"
grep -qx $'bar\tbayan\tthe cache would have reused entry 1f2e for a run that ended fail' <<<"$(lists "$b")" || fail "the bayan row is missing"
[ "$(lists "$b" | wc -l | tr -d ' ')" = 3 ] || fail "the lists file is not its row plus the two bar rows"
[ "$(cat other.txt)" = changed ] || fail "the other modified file was touched"
echo other > other.txt
[ "$(grep -c '^pr create' "$t/gh.log")" = 1 ] || fail "gh did not run pr create exactly once: $(cat "$t/gh.log")"
grep -q '^pr create .*--base dev --head result-cache/bar-11-1\b' "$t/gh.log" || fail "gh was called with: $(cat "$t/gh.log")"
grep -q -- '--title chore(result-cache): bar golden, bayan' "$t/gh.log" || fail "the PR title is not the commit subject: $(cat "$t/gh.log")"
merge 11

base=$(tip); refs=$(branches); : > "$t/gh.log"
out="$(GITHUB_RUN_ID=12 bash $bar "$t/log")" || fail "rows already there exited non-zero: $out"
[ "$(tip)" = "$base" ] && [ "$(branches)" = "$refs" ] || fail "rows already there pushed something"
[ ! -s "$t/gh.log" ] || fail "rows already there called gh"
grep -q 'already barred.*golden, bayan' <<< "$out" || fail "rows already there said: $out"

printf 'bar\tscripts\tfirst reason\nbar\tscripts\tsecond reason\nbar\tscripts\tthird reason\nbar\tscripts\tfirst reason\n' > "$t/many"
base=$(tip)
out="$(GITHUB_RUN_ID=7 bash $bar "$t/many")" || fail "three rows for one part exited non-zero: $out"
[ "$(git -C "$t/origin.git" diff "$base" result-cache/bar-7-1 | grep -c $'^+bar\t')" = 1 ] || fail "three rows for one part did not add exactly one row"
grep -qxF $'bar\tscripts\tfirst reason (and 2 more; nightly run 7)' <<<"$(lists result-cache/bar-7-1)" || fail "the capped row is not 'first reason (and 2 more; nightly run 7)'"
grep -q 'nightly run 7' "$t/gh.log" || fail "the PR body does not hold the rows and the run id: $(cat "$t/gh.log")"
merge 7

printf 'bar\tsingle\tonly reason\n' > "$t/single"
out="$(GITHUB_RUN_ID=8 bash $bar "$t/single")" || fail "one row exited non-zero: $out"
grep -qxF $'bar\tsingle\tonly reason' <<<"$(lists result-cache/bar-8-1)" || fail "a single row got a suffix or is missing"
merge 8

printf 'bar\tscripts\tanother reason\n' > "$t/barred"
base=$(tip); refs=$(branches)
out="$(GITHUB_RUN_ID=13 bash $bar "$t/barred")" || fail "a barred part exited non-zero: $out"
[ "$(tip)" = "$base" ] && [ "$(branches)" = "$refs" ] || fail "a part already barred pushed something"
grep -q 'already barred.*scripts' <<< "$out" || fail "a part already barred said: $out"

printf 'bar\talpha\ta1\nbar\tbeta\tb1\nbar\talpha\ta2\n' > "$t/two"
out="$(GITHUB_RUN_ID=9 bash $bar "$t/two")" || fail "two parts exited non-zero: $out"
[ "$(git -C "$t/origin.git" log -1 --format=%s result-cache/bar-9-1)" = "chore(result-cache): bar alpha, beta" ] || fail "two parts: the commit message is wrong"
grep -qxF $'bar\talpha\ta1 (and 1 more; nightly run 9)' <<<"$(lists result-cache/bar-9-1)" || fail "two parts: the alpha row is wrong"
grep -qxF $'bar\tbeta\tb1' <<<"$(lists result-cache/bar-9-1)" || fail "two parts: the beta row is wrong"
merge 9

printf 'verify golden: 3 reads, every read declared\n' > "$t/clean"
base=$(tip); refs=$(branches); : > "$t/gh.log"
out="$(GITHUB_RUN_ID=14 bash $bar "$t/clean")" || fail "a log with no bar row exited non-zero"
[ "$(tip)" = "$base" ] && [ "$(branches)" = "$refs" ] && [ ! -s "$t/gh.log" ] || fail "a log with no bar row pushed or called gh"

printf 'bar\truntime\tread /etc/x outside the declared inputs\n' > "$t/once"
base=$(tip); : > "$t/gh.log"
out="$(bash $bar "$t/once")" || fail "no run id exited non-zero: $out"
grep -qE -- '--head result-cache/bar-[0-9]{14}-1( |$)' "$t/gh.log" || fail "no run id: the branch is not a UTC timestamp: $(cat "$t/gh.log")"
[ "$(tip)" = "$base" ] || fail "no run id: dev on the remote moved"

printf 'bar\tparity\tused the network (AF_INET)\n' > "$t/twice"
touch "$t/ghfail"; base=$(tip); rc=0
out="$(GITHUB_RUN_ID=15 bash $bar "$t/twice" 2>&1)" || rc=$?
[ $rc = 1 ] || fail "a failing gh exited $rc: $out"
[ "$(tip)" = "$base" ] || fail "a failing gh still moved dev"
grep -qx $'bar\tparity\tused the network (AF_INET)' <<<"$(sed -n '/by hand/,$p' <<< "$out")" || fail "a failing gh did not print the row for a human: $out"
grep -q "the rows are on origin/result-cache/bar-15-1; open a PR from it or add them by hand" <<< "$out" || fail "a failing gh did not name the pushed branch: $out"
rm -f "$t/ghfail"

printf 'bar\talpha2\ta\n' > "$t/att"
: > "$t/gh.log"
for a in 1 2; do GITHUB_RUN_ID=40 GITHUB_RUN_ATTEMPT=$a bash $bar "$t/att" > /dev/null 2>&1 || fail "attempt $a exited non-zero"; done
[ "$(grep -c '^pr create' "$t/gh.log")" = 2 ] && git -C "$t/origin.git" rev-parse -q --verify refs/heads/result-cache/bar-40-1 > /dev/null && git -C "$t/origin.git" rev-parse -q --verify refs/heads/result-cache/bar-40-2 > /dev/null || fail "a re-run attempt did not push a new branch and open a PR: $(branches)"

printf 'bar\tproposed\tp\n' > "$t/prop"
GITHUB_RUN_ID=50 bash $bar "$t/prop" > /dev/null 2>&1 || fail "proposing exited non-zero"
echo result-cache/bar-50-1 > "$t/prlist"; refs=$(branches); : > "$t/gh.log"
out="$(GITHUB_RUN_ID=51 bash $bar "$t/prop" 2>&1)" || fail "a part in an open PR exited non-zero: $out"
[ "$(branches)" = "$refs" ] && ! grep -q '^pr create' "$t/gh.log" || fail "a part in an open PR pushed or opened a PR: $out"
grep -q 'result-cache/bar-50-1.*proposed' <<< "$out" || fail "a part in an open PR did not name the PR head: $out"
touch "$t/listfail"
out="$(GITHUB_RUN_ID=52 bash $bar "$t/prop" 2>&1)" || fail "a failing pr list exited non-zero: $out"
grep -qi 'warning' <<< "$out" && git -C "$t/origin.git" rev-parse -q --verify refs/heads/result-cache/bar-52-1 > /dev/null || fail "a failing pr list: no warning or no push: $out"
rm -f "$t/listfail" "$t/prlist"

printf 'bar\ttok\tt\n' > "$t/tok"; tokv=$(printf 't%.0s' $(seq 1 90))
out="$(GITHUB_ACTIONS= GH_TOKEN=$tokv GITHUB_SERVER_URL=https://example.test GITHUB_RUN_ID=60 bash $bar "$t/tok" 2>&1)" || fail "token case exited non-zero"
! grep -q '::add-mask::' <<< "$out" || fail "outside Actions the auth header was printed as ::add-mask::: $out"
exp=$(printf 'x-access-token:%s' "$tokv" | base64 | tr -d '\n')
[ "$(cat "$t/genv")" = "$(printf 'GIT_CONFIG_COUNT=2\nGIT_CONFIG_KEY_0=core.hooksPath\nGIT_CONFIG_KEY_1=http.https://example.test/.extraheader\nGIT_CONFIG_VALUE_0=/dev/null\nGIT_CONFIG_VALUE_1=AUTHORIZATION: basic %s' "$exp")" ] || fail "the exported git config is: $(cat "$t/genv")"

printf 'bar\trefused\tr\n' > "$t/ref"
git push -q origin "$(git commit-tree 'HEAD^{tree}' -m x):refs/heads/result-cache/bar-70-1"
: > "$t/gh.log"; rc=0
out="$(GITHUB_RUN_ID=70 bash $bar "$t/ref" 2>&1)" || rc=$?
[ $rc = 1 ] && ! grep -q '^pr create' "$t/gh.log" && grep -qx $'bar\trefused\tr' <<< "$out" || fail "a refused push: exit $rc, gh log $(cat "$t/gh.log"), out: $out"

printf 'bar\ttok2\tt\n' > "$t/tok2"
out="$(GITHUB_ACTIONS=true GH_TOKEN=$tokv GITHUB_SERVER_URL=https://example.test GITHUB_RUN_ID=61 bash $bar "$t/tok2" 2>&1)" || fail "token case in Actions exited non-zero"
grep -qx "::add-mask::$exp" <<< "$out" || fail "in Actions the auth header was not masked: $out"

# gh is asked past its 30-row default, for the repository of the remote (a github URL rewritten to the bare repo here)
printf 'bar\trepo\tr\n' > "$t/reporows"; : > "$t/gh.log"
git config url."$t/origin.git".insteadOf https://github.example/o/r.git; git remote set-url origin https://github.example/o/r.git
GITHUB_RUN_ID=62 bash $bar "$t/reporows" > /dev/null 2>&1 || fail "a github remote URL exited non-zero"
git remote set-url origin "$t/origin.git"
grep -q '^pr list --repo github.example/o/r .*--limit 1000' "$t/gh.log" || fail "pr list is not asked for the remote's repository past 30 rows: $(cat "$t/gh.log")"
grep -q '^pr create --repo github.example/o/r ' "$t/gh.log" || fail "pr create is not for the remote's repository: $(cat "$t/gh.log")"

rc=0; bash $bar > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "no argument exited $rc, not 2"
rc=0; bash $bar "$t/missing" > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "an unreadable rows file exited $rc, not 2"
cd "$root"; rm -rf "$t"
echo "result-cache-bar tests passed"

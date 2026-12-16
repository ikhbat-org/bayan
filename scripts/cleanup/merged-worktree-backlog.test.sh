#!/usr/bin/env bash
# merged-worktree-backlog on a fixture repo: a merged worktree goes with its branch, an unmerged, a recent, a dirty one
# stay; a merged one holding ignored scratch waits for --delete-worktree-scratch while build output alone does not; a
# detached worktree in dev goes, one with an unreadable HEAD stays; a path with spaces goes; the dry run changes nothing.
# Kept too: a worktree a process sits in, every worktree when lsof gives nothing, one with a bisect in progress, one whose
# git status fails, one with a stopped sequencer run, one opened between the first snapshot and its removal, a busy one
# whose path holds a backslash, one whose path is not plain ASCII; untracked files count even under status.showUntrackedFiles=no; TestResults/ is scratch; a
# gone worktree's record is never pruned.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "$0")/../.." && pwd)"
script="$root/scripts/cleanup/merged-worktree-backlog.sh"
r="$root/tmp/cleanup-mwb-test"
rm -rf "$r" && mkdir -p "$r" && cd "$r"
export GIT_ALLOW_PROTECTED=1  # fixture repo: its dev branch is the subject under test
old="2020-01-01T00:00:00"
g() { GIT_COMMITTER_DATE="$old" GIT_AUTHOR_DATE="$old" git -c user.email=t@t -c user.name=t "$@"; }
busypid=; busy2pid=
trap 'kill $busypid $busy2pid 2>/dev/null || true' EXIT
git init -q -b dev && git config core.hooksPath /dev/null && git config status.showUntrackedFiles no
printf 'tmp/\nbin/\nTestResults/\n' > .gitignore && git add .gitignore && g commit -q -m base
gnow() { git -c user.email=t@t -c user.name=t "$@"; }
for b in merged scratch build unmerged dirty locked readded spaced main busy bisect badindex testres gonewt seq alate bslash; do g branch "$b"; done
gnow branch recent
g switch -q merged && g commit -q --allow-empty -m m && g switch -q dev && g merge -q --no-ff merged -m mm
g switch -q unmerged && g commit -q --allow-empty -m u && g switch -q dev
for b in merged scratch build unmerged dirty recent main busy bisect badindex testres gonewt seq alate; do g worktree add -q ".worktrees/$b" "$b"; done
g worktree add -q '.worktrees/back\slash' bslash
g branch cafe && g worktree add -q .worktrees/café cafe
(cd .worktrees/busy && exec sleep 600) & busypid=$!
(cd '.worktrees/back\slash' && exec sleep 600) & busy2pid=$!
mkdir .git/worktrees/seq/sequencer
# An lsof that sees .worktrees/alate open from its second call on: a process that arrived after the first snapshot.
# alate sorts first among the removable worktrees, so its own removal check is that second call.
printf '#!/usr/bin/env bash\nlsof "$@"\n[ -e "%s/late-marker" ] && printf "n%%s\\n" "%s/.worktrees/alate"\ntouch "%s/late-marker"\n' \
  "$r" "$r" "$r" > late-lsof.sh && chmod +x late-lsof.sh
touch .git/worktrees/bisect/BISECT_LOG
echo garbage > .git/worktrees/badindex/index
mkdir -p .worktrees/testres/TestResults && echo x > .worktrees/testres/TestResults/run.trx
rm -rf .worktrees/gonewt
g worktree add -q --detach .worktrees/detached dev
g worktree add -q .worktrees/locked locked && git worktree lock .worktrees/locked
gnow worktree add -q .worktrees/readded readded
g branch broken && g worktree add -q .worktrees/broken broken && echo "gitdir: $r/nowhere" > .worktrees/broken/.git
g worktree add -q ".worktrees/with space" spaced
g worktree add -q --detach .worktrees/nohead dev && echo garbage > .git/worktrees/nohead/HEAD
mkdir -p .worktrees/scratch/tmp .worktrees/build/bin && echo x > .worktrees/scratch/tmp/run.log && echo x > .worktrees/build/bin/a.dll
echo x > .worktrees/dirty/new.txt
fail() { echo "FAIL: $1"; echo "$out"; cd "$root"; exit 1; }

out="$(bash "$script")"
for w in merged build detached; do grep -q "^would: git worktree remove .worktrees/$w$" <<<"$out" || fail "$w not listed"; done
grep -q "^would: git branch -d merged (in dev)$" <<<"$out" || fail "merged branch not listed"
grep -q "^would: git worktree remove .worktrees/with space$" <<<"$out" || fail "a path with spaces not listed"
grep -q "^keep:  .worktrees/nohead (HEAD unreadable)$" <<<"$out" || fail "a detached worktree with an unreadable HEAD not kept"
grep -q "^keep:  .worktrees/unmerged (unmerged not in dev)$" <<<"$out" || fail "unmerged not kept"
grep -q "^keep:  .worktrees/recent (recent moved in the last 24h)$" <<<"$out" || fail "recent not kept"
grep -q "^keep:  .worktrees/dirty (modified or untracked files)$" <<<"$out" || fail "dirty not kept"
grep -q "^hold:  .worktrees/scratch (ignored files beyond build output: tmp/ ;" <<<"$out" || fail "scratch not held"
grep -q "^keep:  .worktrees/locked (locked)$" <<<"$out" || fail "locked not kept"
grep -q "^keep:  .worktrees/readded (readded moved in the last 24h)$" <<<"$out" || fail "a fresh worktree of an old branch not kept"
grep -q "^keep:  .worktrees/broken (when it last moved is unreadable)$" <<<"$out" || fail "a worktree with unreadable times not kept"
grep -q "^keep:  .worktrees/main (main is long-lived)$" <<<"$out" || fail "a main checkout not kept"
grep -q "^keep:  .worktrees/busy (a process has it as cwd or holds a file in it)$" <<<"$out" || fail "a busy worktree not kept"
grep -q "^keep:  .worktrees/bisect (git operation in progress: BISECT_LOG)$" <<<"$out" || fail "a bisect in progress not kept"
grep -q "^keep:  .worktrees/badindex (git status failed)$" <<<"$out" || fail "a failing git status not kept"
grep -q "^hold:  .worktrees/testres (ignored files beyond build output: TestResults/ ;" <<<"$out" || fail "TestResults not held"
grep -q "^skip:  .worktrees/gonewt is gone" <<<"$out" || fail "a gone worktree not listed"
grep -q "^keep:  .worktrees/seq (git operation in progress: sequencer)$" <<<"$out" || fail "a sequencer run not kept"
grep -q "^keep:  .worktrees/back.slash (a process has it as cwd or holds a file in it)$" <<<"$out" || fail "a busy path with a backslash not kept"
grep -q "^would: git worktree remove .worktrees/alate$" <<<"$out" || fail "alate not listed"
grep -q "^keep:  .worktrees/café (its path has characters beyond printable ASCII; the open-files check cannot match it)$" <<<"$out" || fail "a non-ASCII path not kept"
grep -q "^would remove 5, kept " <<<"$out" || fail "no would-remove count"
if grep -v "^skip:" <<<"$out" | grep -q "prune"; then fail "prune offered"; fi
[ "$(git worktree list | wc -l | tr -d ' ')" = 23 ] || fail "dry run changed something"
out="$(CLEANUP_LSOF=false bash "$script")"
if grep -q "^would:" <<<"$out"; then fail "a removal offered with no open-files snapshot"; fi
grep -q "^keep:  .worktrees/merged (open-files check gave nothing; is lsof there?)$" <<<"$out" || fail "no lsof reason"

out="$(CLEANUP_LSOF="$r/late-lsof.sh" bash "$script" -e)"
grep -q "^keep:  .worktrees/alate (a process opened it during the run)$" <<<"$out" || fail "alate not kept at removal"
[ -d .worktrees/alate ] || fail "alate removed"
for w in merged build detached "with space"; do [ ! -d ".worktrees/$w" ] || fail "$w not removed"; done
for w in busy bisect badindex testres seq 'back\slash' café; do [ -d ".worktrees/$w" ] || fail "$w removed"; done
git worktree list --porcelain | grep -q "/.worktrees/gonewt$" || fail "a gone worktree's record was pruned"
kill $busypid $busy2pid 2>/dev/null || true
! git rev-parse -q --verify spaced >/dev/null || fail "the branch of the path with spaces not deleted"
for w in scratch unmerged dirty recent; do [ -d ".worktrees/$w" ] || fail "$w removed"; done
! git rev-parse -q --verify merged >/dev/null && git rev-parse -q --verify unmerged >/dev/null || fail "branch handling wrong"

out="$(bash "$script" -e --delete-worktree-scratch)"
[ ! -d .worktrees/scratch ] && ! git rev-parse -q --verify scratch >/dev/null || fail "scratch not removed with its flag"
for w in unmerged dirty recent; do [ -d ".worktrees/$w" ] || fail "$w removed on the second run"; done
for w in locked readded broken nohead main; do [ -d ".worktrees/$w" ] || fail "$w removed"; done
git rev-parse -q --verify main >/dev/null || fail "branch main deleted"
out="$(bash "$script" -e)" || fail "a run with nothing left to do failed (a locked worktree is not a failure)"
# --into: a worktree whose branch only a feature branch holds stays without the flag; with it the worktree goes and the
# branch stays; the feature branch's own worktree stays; an unknown target is refused.
g switch -q dev && g branch feat && g branch task
g switch -q task && g commit -q --allow-empty -m t && g switch -q feat && g merge -q --no-ff task -m mt && g switch -q dev
g worktree add -q .worktrees/task task && g worktree add -q .worktrees/feat feat
out="$(bash "$script" -e)"
[ -d .worktrees/task ] || fail "a branch held only by feat removed without --into"
grep -q "^keep:  .worktrees/task (task not in dev)$" <<<"$out" || fail "task not kept without --into"
out="$(bash "$script" --into feat)"
grep -q "^would: keep branch task (in feat, not yet in dev)$" <<<"$out" || fail "task branch not listed as kept with --into feat"
out="$(bash "$script" -e --into feat)"
[ ! -d .worktrees/task ] || fail "task worktree not removed with --into feat"
git rev-parse -q --verify task >/dev/null || fail "task branch deleted with --into feat"
[ -d .worktrees/feat ] && git rev-parse -q --verify feat >/dev/null || fail "the --into target's worktree or branch removed"
if bash "$script" --into nosuch >/dev/null; then fail "an unknown --into branch accepted"; fi
# --patches-in-dev: a branch whose one commit dev took by cherry-pick loses its worktree and keeps its branch; one with
# a commit dev lacks stays.
g branch picked && g branch partial
g switch -q picked && echo p > p.txt && g add p.txt && g commit -q -m p && g switch -q dev && g cherry-pick -x picked >/dev/null
g switch -q partial && echo p > p.txt && g add p.txt && g commit -q -m p && echo q > q.txt && g add q.txt && g commit -q -m q
g switch -q dev && g worktree add -q .worktrees/picked picked && g worktree add -q .worktrees/partial partial
# A detached worktree at a merge whose own diff dev lacks stays, though `git cherry` lists no '+' for it.
g branch mbase && g branch mside && g switch -q mside && echo s > s.txt && g add s.txt && g commit -q -m s
g switch -q dev && g cherry-pick -x mside >/dev/null && g switch -q mbase && g merge -q --no-ff --no-commit mside >/dev/null
echo e > e.txt && g add e.txt && g commit -q -m medit && medit="$(git rev-parse HEAD)" && g switch -q dev
g worktree add -q --detach .worktrees/mdetached "$medit"
out="$(bash "$script" -e)"
[ -d .worktrees/picked ] || fail "a cherry-picked branch removed without --patches-in-dev"
out="$(bash "$script" --patches-in-dev)"
grep -q "^would: keep branch picked (its patches are in dev, its commits are not)$" <<<"$out" || fail "picked not listed"
grep -q "^keep:  .worktrees/partial (partial not in dev)$" <<<"$out" || fail "partial not kept"
out="$(bash "$script" -e --patches-in-dev)"
[ ! -d .worktrees/picked ] && git rev-parse -q --verify picked >/dev/null || fail "picked: worktree kept or branch deleted"
[ -d .worktrees/partial ] || fail "partial removed with --patches-in-dev"
[ -d .worktrees/mdetached ] || fail "a detached worktree at an edited merge removed with --patches-in-dev"
# Run from a linked worktree holding dev (the main one on another branch): neither it nor dev is a target.
g switch -q -c side && g worktree add -q .worktrees/devwt dev
out="$(cd .worktrees/devwt && bash "$script" -e)" || fail "run from a linked dev worktree failed"
[ -d .worktrees/devwt ] && git rev-parse -q --verify dev >/dev/null || fail "the worktree it ran from, or dev, was removed"
if grep -q "devwt" <<<"$out"; then fail "the worktree it ran from was considered"; fi
cd "$root"; echo ok

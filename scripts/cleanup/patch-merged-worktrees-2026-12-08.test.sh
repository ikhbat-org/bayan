#!/usr/bin/env bash
# patch-merged-worktrees on a fixture repo: a branch whose patch is cherry-picked into dev goes; one with a unique patch,
# a locked one, a dirty one and a recent one stay; ignored scratch waits for --delete-worktree-scratch; a missing
# feat/027-effects is refused; the dry run changes nothing.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
script="$root/scripts/cleanup/patch-merged-worktrees-2026-12-08.sh"
r="$root/tmp/cleanup-pmw-test"
rm -rf "$r" && mkdir -p "$r" && cd "$r"
export GIT_ALLOW_PROTECTED=1
old="2020-01-01T00:00:00"
g() { GIT_COMMITTER_DATE="$old" GIT_AUTHOR_DATE="$old" git -c user.email=t@t -c user.name=t "$@"; }
fail() { echo "FAIL: $1"; echo "$out"; cd "$root"; exit 1; }
git init -q -b dev && git config core.hooksPath /dev/null
printf 'tmp/\n.worktrees/\n' > .gitignore && git add .gitignore && g commit -q -m base
if out="$(bash "$script" 2>&1)"; then fail "a missing feat/027-effects accepted"; fi
g branch feat/027-effects
# picked: patch in dev under another sha. scratch: same, with ignored tmp/. uniq: a patch nowhere else.
for b in chore/worker-bench-opus chore/worker-bench-sonnet chore/worker-p029-gate chore/worker-rev1203b chore/worker-w1c-fix3; do
  g switch -q -c "$b" dev && echo "$b" > "${b##*/}.txt" && git add . && g commit -q -m "$b" && g switch -q dev
  [ "$b" = chore/worker-bench-sonnet ] || g cherry-pick "$b" >/dev/null
done
for b in bench-opus bench-sonnet p029-gate rev1203b; do g worktree add -q ".worktrees/$b" "chore/worker-$b"; done
git worktree lock .worktrees/p029-gate
mkdir -p .worktrees/rev1203b/tmp && echo x > .worktrees/rev1203b/tmp/review.md
find .worktrees -exec touch -t 202001010000 {} +
out="$(bash "$script")"
grep -q "^would remove: chore/worker-bench-opus .*/.worktrees/bench-opus$" <<<"$out" || fail "picked branch not listed"
grep -q "^would remove: chore/worker-w1c-fix3 (no worktree)$" <<<"$out" || fail "picked branch without worktree not listed"
grep -q "^keep:  chore/worker-bench-sonnet (1 patches not in dev, [0-9]* not in feat/027-effects)$" <<<"$out" || fail "unique not kept"
grep -q "^keep:  .*/.worktrees/p029-gate (locked)$" <<<"$out" || fail "locked not kept"
grep -q "^hold:  .*/.worktrees/rev1203b (ignored files: tmp/ ;" <<<"$out" || fail "scratch not held"
grep -q "^gone:  chore/worker-fiber-csharp$" <<<"$out" || fail "missing branch not reported"
[ "$(git worktree list | wc -l | tr -d ' ')" = 5 ] || fail "dry run changed something"
out="$(bash "$script" -e)"
[ ! -d .worktrees/bench-opus ] && ! git rev-parse -q --verify chore/worker-bench-opus >/dev/null || fail "picked not removed"
! git rev-parse -q --verify chore/worker-w1c-fix3 >/dev/null || fail "picked without worktree not deleted"
for w in bench-sonnet p029-gate rev1203b; do [ -d ".worktrees/$w" ] || fail "$w removed"; done
out="$(bash "$script" -e --delete-worktree-scratch)"
[ ! -d .worktrees/rev1203b ] || fail "scratch not removed with its flag"
[ -d .worktrees/p029-gate ] && [ -d .worktrees/bench-sonnet ] || fail "locked or unique removed"
echo x > .worktrees/bench-sonnet/new.txt
g switch -q -c chore/worker-bench2-opus dev && echo n > n.txt && git add . && git -c user.email=t@t -c user.name=t commit -q -m n
g switch -q dev && g cherry-pick chore/worker-bench2-opus >/dev/null
out="$(bash "$script")"
grep -q "^keep:  chore/worker-bench2-opus (moved in the last 24h)$" <<<"$out" || fail "recent branch not kept"
for b in chore/pin-a chore/pin-b; do
  g switch -q -c "$b" dev && echo "$b" > "${b##*/}.txt" && git add . && g commit -q -m "$b" && g switch -q dev
done
printf '# triaged\nchore/pin-a %s\nchore/pin-b %s\n' "$(git rev-parse chore/pin-a)" "$(git rev-parse dev)" > pins.txt
out="$(bash "$script" --pinned pins.txt)"
grep -q "^would remove: chore/pin-a (no worktree)$" <<<"$out" || fail "pinned branch with unique patch not listed"
grep -q "^keep:  chore/pin-b (tip [0-9a-f]* is not the pinned [0-9a-f]*)$" <<<"$out" || fail "moved pin not kept"
! grep -q bench-sonnet <<<"$out" || fail "pinned run looked past the pin file"
out="$(bash "$script" -e --pinned pins.txt)"
! git rev-parse -q --verify chore/pin-a >/dev/null || fail "pinned branch not deleted"
git rev-parse -q --verify chore/pin-b >/dev/null || fail "moved pin deleted"
printf 'chore/pin-b %s\n' "$(git rev-parse --short chore/pin-b)" > short.txt
if out="$(bash "$script" --pinned short.txt 2>&1)"; then fail "short sha accepted"; fi
printf 'feat/027-effects %s\n' "$(git rev-parse feat/027-effects)" > long.txt
if out="$(bash "$script" --pinned long.txt 2>&1)"; then fail "long-lived branch accepted"; fi
git rev-parse -q --verify feat/027-effects >/dev/null || fail "long-lived branch deleted"
g branch chore/pin-c dev~1
printf 'chore/pin-c %s' "$(git rev-parse chore/pin-c)" > nonl.txt
out="$(bash "$script" --pinned nonl.txt)"
grep -q "^would remove: chore/pin-c (no worktree)$" <<<"$out" || fail "last line without newline dropped"
g switch -q -c chore/pin-d dev~1 && g switch -q dev && g worktree add -q .worktrees/pin-d chore/pin-d
mkdir -p .worktrees/pin-d/tmp/locked/x && chmod a-w .worktrees/pin-d/tmp/locked
find .worktrees/pin-d -exec touch -h -t 202001010000 {} +
printf 'chore/pin-d %s\n' "$(git rev-parse chore/pin-d)" > ro.txt
out="$(bash "$script" -e --delete-worktree-scratch --pinned ro.txt)"
chmod u+w .worktrees/pin-d/tmp/locked
grep -q "^keep:  .*/.worktrees/pin-d (unwritable dir tmp/locked; chmod -R u+w it first)$" <<<"$out" || fail "unwritable dir not kept"
[ -f .worktrees/pin-d/.git ] || fail "worktree with unwritable dir half-removed"
if out="$(bash "$script" --save-dirty saved 2>&1)"; then fail "--save-dirty without --pinned accepted"; fi
for b in pin-e pin-f; do
  g switch -q -c "chore/$b" dev~1 && g switch -q dev && g worktree add -q ".worktrees/$b" "chore/$b"
  echo changed >> ".worktrees/$b/.gitignore"; echo new > ".worktrees/$b/new.txt"
  mkdir -p ".worktrees/$b/tmp" && echo scratch > ".worktrees/$b/tmp/s.txt"
  find ".worktrees/$b" -exec touch -h -t 202001010000 {} +
done
git -C .worktrees/pin-e rm -q --cached .gitignore
printf 'chore/pin-e %s\nchore/pin-f %s\n' "$(git rev-parse chore/pin-e)" "$(git rev-parse chore/pin-f)" > dirty.txt
out="$(bash "$script" --delete-worktree-scratch --pinned dirty.txt)"
grep -q "^keep:  .*/.worktrees/pin-e (modified or untracked files)$" <<<"$out" || fail "dirty kept without --save-dirty"
out="$(bash "$script" --delete-worktree-scratch --pinned dirty.txt --save-dirty saved)"
grep -q "^would remove: chore/pin-e .*/.worktrees/pin-e (dirty, saved first)$" <<<"$out" || fail "dirty not listed with --save-dirty"
[ ! -e saved ] || fail "dry run created the save dir"
mkdir -p saved && echo old > saved/pin-f.patch
out="$(bash "$script" -e --delete-worktree-scratch --pinned dirty.txt --save-dirty saved 2>&1)"
grep -q "^keep:  .*/.worktrees/pin-f (saving its changes failed)$" <<<"$out" || fail "existing patch overwritten or not kept"
[ "$(cat saved/pin-f.patch)" = old ] && [ -d .worktrees/pin-f ] || fail "pin-f touched"
[ ! -d .worktrees/pin-e ] && ! git rev-parse -q --verify chore/pin-e >/dev/null || fail "dirty pinned not removed"
grep -q '^ D .gitignore\|^D  .gitignore' saved/pin-e.status && [ ! -e saved/.pin-e.index ] || fail "status not saved or scratch index left"
g worktree add -q --detach .worktrees/restore "$(git rev-parse chore/pin-f)"
git -C .worktrees/restore apply "$r/saved/pin-e.patch" || fail "saved patch does not apply"
[ "$(tail -1 .worktrees/restore/.gitignore)" = changed ] && [ "$(cat .worktrees/restore/new.txt)" = new ] || fail "patch lost a change"
[ ! -e .worktrees/restore/tmp/s.txt ] || fail "ignored file in the patch"
for b in pin-g pin-h; do
  g switch -q -c "chore/$b" dev~1 && g switch -q dev && g worktree add -q ".worktrees/$b" "chore/$b"
done
echo staged >> .worktrees/pin-g/.gitignore; git -C .worktrees/pin-g add .gitignore; echo edited >> .worktrees/pin-g/.gitignore
git init -q .worktrees/pin-h/nested && echo inner > .worktrees/pin-h/nested/f.txt
git -C .worktrees/pin-h/nested add f.txt && git -C .worktrees/pin-h/nested -c user.name=t -c user.email=t@t commit -q -m i
find .worktrees/pin-g .worktrees/pin-h -exec touch -h -t 202001010000 {} +
printf 'chore/pin-g %s\nchore/pin-h %s\n' "$(git rev-parse chore/pin-g)" "$(git rev-parse chore/pin-h)" > dirty2.txt
out="$(bash "$script" -e --pinned dirty2.txt --save-dirty saved 2>&1)"
grep -q "staged changes that differ" <<<"$out" && [ -d .worktrees/pin-g ] && [ ! -e saved/pin-g.patch ] \
  && [ ! -e saved/pin-g.status ] || fail "staged-then-edited worktree removed"
grep -q "nested repository" <<<"$out" && [ -f .worktrees/pin-h/nested/f.txt ] && [ ! -e saved/pin-h.patch ] \
  && [ ! -e saved/pin-h.patch.raw ] || fail "nested repository removed"
# a pinned branch whose worktree is stopped mid-rebase is listed detached by git worktree: still kept, ref intact
g switch -q -c chore/pin-r dev~1 && echo r > r.txt && git add r.txt && g commit -q -m r && g switch -q dev
g worktree add -q .worktrees/pin-r chore/pin-r
g -C .worktrees/pin-r rebase -x false dev >/dev/null 2>&1 || true
[ -d .worktrees/pin-r/.git ] || [ -f .worktrees/pin-r/.git ] || fail "fixture: no worktree"
find .worktrees/pin-r -exec touch -h -t 202001010000 {} +
printf 'chore/pin-r %s\n' "$(git rev-parse chore/pin-r)" > rebase.txt
out="$(bash "$script" -e --pinned rebase.txt)"
grep -q "^keep:  chore/pin-r (being rebased or bisected in .*/.worktrees/pin-r)$" <<<"$out" || fail "mid-rebase branch not kept"
git rev-parse -q --verify chore/pin-r >/dev/null || fail "mid-rebase branch deleted"
# the same with the worktree directory gone (prunable): its gitdir still records the rebase
rm -rf .worktrees/pin-r
out="$(bash "$script" -e --pinned rebase.txt)"
grep -q "^keep:  chore/pin-r (being rebased or bisected in .*/.worktrees/pin-r)$" <<<"$out" || fail "mid-rebase branch of a pruned worktree not kept"
# status.showUntrackedFiles=no must not hide an untracked file from the dirty check
g switch -q -c chore/pin-u dev~1 && g switch -q dev && g worktree add -q .worktrees/pin-u chore/pin-u
echo u > .worktrees/pin-u/untracked.txt
find .worktrees/pin-u -exec touch -h -t 202001010000 {} +
printf 'chore/pin-u %s\n' "$(git rev-parse chore/pin-u)" > untracked.txt
out="$(GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=status.showUntrackedFiles GIT_CONFIG_VALUE_0=no bash "$script" -e --pinned untracked.txt)"
grep -q "^keep:  .*/.worktrees/pin-u (modified or untracked files)$" <<<"$out" || fail "untracked file hidden by status.showUntrackedFiles=no"
[ -d .worktrees/pin-u ] || fail "pin-u removed"
cd "$root"; echo ok

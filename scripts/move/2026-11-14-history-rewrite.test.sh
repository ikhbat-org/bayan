#!/usr/bin/env bash
# Tests 2026-11-14-history-rewrite.sh on throwaway repos under tmp/: the dry run changes nothing, the real run
# end to end (worktree branch left, its command printed, nothing pushed, the printed undo), and the refusals.
# Prints PASS or the failures.
set -u
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
HERE=$(cd "$(dirname "$0")" && pwd -P)
ROOT=$(cd "$HERE/../.." && pwd -P)
FX=$ROOT/tmp/history-rewrite-1114-test
export GIT_CEILING_DIRECTORIES=$ROOT/tmp
unset GIT_ALLOW_PROTECTED
fails=0
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }
me() { GIT_AUTHOR_NAME=User GIT_AUTHOR_EMAIL=syed@beparey.com GIT_COMMITTER_NAME=User GIT_COMMITTER_EMAIL=syed@beparey.com "$@"; }
bot() { GIT_AUTHOR_NAME=Claude GIT_AUTHOR_EMAIL=noreply@anthropic.com GIT_COMMITTER_NAME=Claude GIT_COMMITTER_EMAIL=noreply@anthropic.com "$@"; }

# fixture: user commit, a Claude commit with a trailer, a doc citing it, tag v0.2.0, main, a branch in a linked
# worktree, the main checkout on an unchanged branch, a local bare origin with a branch the repository lacks
fresh() {
  rm -rf "$FX"; mkdir -p "$FX/repo/scripts/move" "$FX/repo/scripts/ci" "$FX/hooks"
  R=$FX/repo WT=$FX/wt
  git -C "$R" init -q -b dev; git -C "$R" config core.hooksPath "$FX/hooks"
  cp "$HERE/2026-11-14-history-rewrite.sh" "$R/scripts/move/"; cp "$ROOT/scripts/ci/check-authors.sh" "$R/scripts/ci/"
  printf 'tmp/\n' > "$R/.gitignore"; printf 'a\n' > "$R/a.txt"
  git -C "$R" add -A; me git -C "$R" commit -q -m "feat: first"
  git -C "$R" branch side
  printf 'b\n' > "$R/b.txt"; git -C "$R" add -A
  bot git -C "$R" commit -q -m "fix: by the bot" -m "Co-Authored-By: Claude Opus <noreply@anthropic.com>"
  BAD=$(git -C "$R" rev-parse --short=12 HEAD)
  git -C "$R" branch feat/wt
  mkdir -p "$R/docs"; printf 'See %s.\n' "$BAD" > "$R/docs/x.md"; git -C "$R" add -A; me git -C "$R" commit -q -m "docs: cite"
  git -C "$R" tag v0.2.0; git -C "$R" branch main
  git -C "$R" checkout -q side
  git -C "$R" worktree add -q "$WT" feat/wt
  git clone -q --bare "$R" "$FX/origin.git"; git -C "$FX/origin.git" branch remote-only dev
  git -C "$R" remote add origin "$FX/origin.git"; git -C "$R" fetch -q origin
  ORIGIN0=$(git -C "$FX/origin.git" for-each-ref)
  WTB0=$(git -C "$R" rev-parse feat/wt)
  TREES0=$(for r in dev main v0.2.0; do git -C "$R" rev-parse "$r^{tree}"; done)
}
state() { git -C "$R" for-each-ref; git -C "$R" config --list --local; git -C "$R" status --porcelain; git -C "$WT" status --porcelain; }
run() { OUT=$(cd "$R" && bash scripts/move/2026-11-14-history-rewrite.sh --backup "$FX/backup.git" "$@" 2>&1); RC=$?; }

# A. dry run: exit 0, nothing in the repository changes, no backup
fresh; S0=$(state); run
[ "$RC" -eq 0 ] || fail "dry run: exit $RC: $OUT"
[ "$(state)" = "$S0" ] || fail "dry run: the repository changed"
[ -e "$FX/backup.git" ] && fail "dry run: made a backup"
case "$OUT" in *"dry run: nothing changed"*) ;; *) fail "dry run: $OUT" ;; esac

# B. real run, the printed worktree command, then the printed undo
fresh; git -C "$R" config review.reviewedthrough "$(git -C "$R" rev-parse dev)"; S0=$(state)
GIT_ALLOW_PROTECTED=1 run --execute --rewrite-history
[ "$RC" -eq 0 ] || fail "real run: exit $RC: $OUT"
for r in $(git -C "$R" for-each-ref --format='%(refname)' refs/heads refs/tags); do
  [ "$r" = refs/heads/feat/wt ] && continue
  (cd "$R" && bash scripts/ci/check-authors.sh "$r" >/dev/null 2>&1) || fail "real run: check-authors fails on $r"
done
[ "$(for r in main v0.2.0; do git -C "$R" rev-parse "$r^{tree}"; done)" = "$(printf '%s\n' "$TREES0" | tail -2)" ] || fail "real run: a tree of main or v0.2.0 changed"
[ "$(git -C "$R" rev-parse dev^1^{tree})" = "$(printf '%s\n' "$TREES0" | head -1)" ] || fail "real run: dev's tree before the SHA-reference merge changed"
git -C "$R" log dev main v0.2.0 --format=%B | grep -q 'Co-Authored-By' && fail "real run: the trailer is still in a message"
NEWBAD=$(git -C "$R" log --format='%h' --abbrev=12 --grep='^fix: by the bot' main)
git -C "$R" show dev:docs/x.md | grep -q "$BAD" && fail "real run: docs/x.md still cites the old SHA"
git -C "$R" show dev:docs/x.md | grep -q "See $NEWBAD\." || fail "real run: docs/x.md does not cite the new SHA $NEWBAD"
[ "$(git -C "$R" config review.reviewedthrough)" = "$(git -C "$R" rev-parse main)" ] || fail "real run: review.reviewedthrough not mapped"
[ "$(git -C "$R" rev-parse feat/wt)" = "$WTB0" ] || fail "real run: the worktree branch was changed"
git -C "$R" rev-parse -q --verify refs/heads/remote-only >/dev/null && fail "real run: created the origin-only branch"
case "$OUT" in *"[ \"\$(git -C $WT rev-parse HEAD)\" = $WTB0 ] && git -C $WT reset -q --keep "*) ;; *) fail "real run: no worktree command: $OUT" ;; esac
case "$OUT" in *"reset --hard"*) fail "real run: prints a reset --hard" ;; esac
[ "$(git -C "$FX/origin.git" for-each-ref)" = "$ORIGIN0" ] || fail "real run: origin changed"
grep -qE '^  GIT_ALLOW_PROTECTED=1 git -C .* push --force-with-lease=refs/heads/dev:[0-9a-f]{40} --force-with-lease=refs/heads/main:[0-9a-f]{40} --force-with-lease=refs/tags/v0.2.0:[0-9a-f]{40} .* dev main refs/tags/v0.2.0$' <<<"$OUT" || fail "real run: no push line: $OUT"
grep -qE "^  after the reset line for feat/wt succeeds: git -C .* push --force-with-lease=refs/heads/feat/wt:$WTB0 .* refs/heads/feat/wt$" <<<"$OUT" || fail "real run: no worktree-branch push line: $OUT"
grep -qE '^  git -C .* push .*refs/heads/feat/wt' <<<"$OUT" && fail "real run: worktree branch in the batched push line: $OUT"
grep -qE '^  option: git push origin --delete remote-only   #' <<<"$OUT" || fail "real run: delete option not exactly the merged origin-only branch: $OUT"
case "$OUT" in *"left out: origin/remote-only exists only on origin and reaches a rewritten commit"*) ;; *) fail "real run: origin-only branch not listed: $OUT" ;; esac
case "$OUT" in *"origin/side"*) fail "real run: an unchanged branch listed: $OUT" ;; esac
CMD=$(printf '%s\n' "$OUT" | grep -F "git -C $WT reset" | sed 's/   # .*//')
printf 'dirty\n' >> "$WT/a.txt"
(eval "$CMD") >/dev/null 2>&1 || fail "worktree command: failed"
(cd "$WT" && bash scripts/ci/check-authors.sh HEAD >/dev/null 2>&1) || fail "worktree command: feat/wt not clean"
[ "$(git -C "$WT" status --porcelain)" = " M a.txt" ] || fail "worktree command: uncommitted change lost or index moved: $(git -C "$WT" status --porcelain)"
git -C "$WT" checkout -q -- a.txt
UNDO=$(printf '%s\n' "$OUT" | sed -n 's/^undo (before pushing): //p')
(cd "$R" && eval "$UNDO") >/dev/null 2>&1 || fail "undo: failed"
[ "$(state)" = "$S0" ] || fail "undo: the repository is not back"

# D. a worktree branch that moved after the run: its printed command refuses, the new commit stays
fresh; GIT_ALLOW_PROTECTED=1 run --execute --rewrite-history
CMD=$(printf '%s\n' "$OUT" | grep -F "git -C $WT reset" | sed 's/   # .*//')
printf 'c\n' > "$WT/c.txt"; git -C "$WT" add -A; me git -C "$WT" commit -q -m "feat: after the mirror"
MOVED=$(git -C "$WT" rev-parse HEAD)
[ -n "$CMD" ] || fail "moved worktree branch: no command printed"
(eval "$CMD") >/dev/null 2>&1 && fail "moved worktree branch: the command did not refuse"
[ "$(git -C "$R" rev-parse feat/wt)" = "$MOVED" ] || fail "moved worktree branch: the new commit is gone"

# E. origin/dev fetched ahead of the local dev: refused before anything, the reason printed
fresh; git -C "$R" checkout -q --detach dev; printf 'o\n' > "$R/o.txt"; git -C "$R" add -A
me git -C "$R" commit -q -m "feat: on origin only"; git -C "$R" update-ref refs/remotes/origin/dev HEAD; git -C "$R" checkout -q side
S0=$(state); GIT_ALLOW_PROTECTED=1 run --execute --rewrite-history
[ "$RC" -eq 1 ] || fail "origin ahead: exit $RC"
case "$OUT" in *"refuse: origin/dev has commits the local dev lacks"*) ;; *) fail "origin ahead: $OUT" ;; esac
[ "$(state)" = "$S0" ] || fail "origin ahead: the repository changed"
[ -e "$FX/backup.git" ] && fail "origin ahead: made a backup"

# F. a fetch during the run moves origin/dev: the printed lease keeps the value checked before the rehearsal
fresh; OD0=$(git -C "$R" rev-parse refs/remotes/origin/dev)
git -C "$R" checkout -q --detach dev; printf 'f\n' > "$R/f.txt"; git -C "$R" add -A
me git -C "$R" commit -q -m "feat: fetched mid-run"; LATER=$(git -C "$R" rev-parse HEAD); git -C "$R" checkout -q side
printf '#!/bin/sh\n[ -e "%s/moved" ] && exit 0\n: > "%s/moved"\ngit update-ref refs/remotes/origin/dev %s\n' "$FX" "$FX" "$LATER" > "$FX/hooks/reference-transaction"
chmod +x "$FX/hooks/reference-transaction"
GIT_ALLOW_PROTECTED=1 run --execute --rewrite-history
[ "$(git -C "$R" rev-parse refs/remotes/origin/dev)" = "$LATER" ] || fail "mid-run fetch: the fixture hook did not move origin/dev"
grep -q -- "--force-with-lease=refs/heads/dev:$OD0 " <<<"$OUT" || fail "mid-run fetch: the lease is not the checked value: $OUT"
rm -f "$FX/hooks/reference-transaction"

# G. a placeholder identity: the rehearsal fails without --map for it, passes with it; --name sets the work dir
fresh; git -C "$R" checkout -q dev; printf 't\n' > "$R/t.txt"; git -C "$R" add -A
GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t git -C "$R" commit -q -m "test: fixture identity"
git -C "$R" checkout -q side; S0=$(state)
run; [ "$RC" -eq 1 ] || fail "t@t unmapped: exit $RC: $OUT"
case "$OUT" in *"rehearsal failed"*) ;; *) fail "t@t unmapped: $OUT" ;; esac
run --name t1 --map t@t --map noreply@anthropic.com
[ "$RC" -eq 0 ] || fail "t@t mapped: exit $RC: $OUT"
[ -d "$R/tmp/history-rewrite-t1/trial.git" ] || fail "--name: no tmp/history-rewrite-t1"
git --git-dir="$R/tmp/history-rewrite-t1/trial.git" log --all --format='%ae %ce' | grep -qE 't@t|anthropic' && fail "t@t mapped: an old identity is left in the mirror"
case "$OUT" in *"push plan (after the real run"*"push --force-with-lease=refs/heads/dev:"*) ;; *) fail "dry run: no push plan: $OUT" ;; esac
[ "$(state)" = "$S0" ] || fail "--map dry run: the repository changed"
run --map 'x <y>'; [ "$RC" -eq 2 ] || fail "--map bad email: exit $RC"

# H. an old copy beside its already-rewritten twin (same tree, parent, message, dates; only the identity differs):
# once mapped they are one commit, so the count drops by exactly that and the rehearsal still passes
fresh; P=$(git -C "$R" rev-parse side); T=$(git -C "$R" rev-parse 'side^{tree}')
export GIT_AUTHOR_DATE='2026-11-01T10:00:00+0000' GIT_COMMITTER_DATE='2026-11-01T10:00:00+0000'
OLD=$(bot git -C "$R" commit-tree "$T" -p "$P" -m "chore: twin" -m "Co-Authored-By: Claude Opus <noreply@anthropic.com>")
NEW=$(me git -C "$R" commit-tree "$T" -p "$P" -m "chore: twin")
unset GIT_AUTHOR_DATE GIT_COMMITTER_DATE
git -C "$R" branch backup/old "$OLD"; git -C "$R" branch twin "$NEW"
AHEAD=$(me git -C "$R" commit-tree "$T" -p "$NEW" -m "docs: on origin only")
git -C "$R" update-ref refs/remotes/origin/twin "$AHEAD"
run --name t2
case "$OUT" in *"1 commit(s) only remote refs reach are not rewritten"*"$AHEAD refs/remotes/origin/twin"*) ;; *) fail "twin: remote-only commit not listed: $OUT" ;; esac
[ "$RC" -eq 0 ] || fail "twin: exit $RC: $OUT"
case "$OUT" in *"1 commit(s) collapse into an identical twin"*) ;; *) fail "twin: collapse not reported: $OUT" ;; esac
[ "$(git --git-dir="$R/tmp/history-rewrite-t2/trial.git" rev-parse backup/old)" = "$(git --git-dir="$R/tmp/history-rewrite-t2/trial.git" rev-parse twin)" ] || fail "twin: the copies did not become one commit"
run --name 'A/B'; [ "$RC" -eq 2 ] || fail "--name bad tag: exit $RC"

# I. push plan: a local branch ahead of origin is pushed (carrying its unpushed commit); one whose origin has a
# commit the local lacks is left out
fresh; printf 'w\n' > "$WT/w.txt"; git -C "$WT" add -A; me git -C "$WT" commit -q -m "feat: unpushed"
git -C "$R" branch feat/div feat/wt~1
DIV=$(me git -C "$R" commit-tree "$(git -C "$R" rev-parse 'feat/div^{tree}')" -p feat/div -m "feat: origin only")
git -C "$R" update-ref refs/remotes/origin/feat/div "$DIV"
run --name t3
[ "$RC" -eq 0 ] || fail "ahead/diverged: exit $RC: $OUT"
grep -qE "^  after the reset line for feat/wt succeeds: git -C .* push --force-with-lease=refs/heads/feat/wt:$WTB0 .* refs/heads/feat/wt$" <<<"$OUT" || fail "local ahead: no push line for feat/wt: $OUT"
case "$OUT" in *"left out: origin/feat/div ($DIV) has commits the local feat/div"*) ;; *) fail "origin ahead: feat/div not left out: $OUT" ;; esac
grep -qE '^  git -C .* push .*refs/heads/feat/div' <<<"$OUT" && fail "origin ahead: feat/div pushed"
SIDEO=$(bot git -C "$R" commit-tree "$(git -C "$R" rev-parse 'side^{tree}')" -p side -m "fix: bot on origin side")
git -C "$R" update-ref refs/remotes/origin/side "$SIDEO"
EARLY=$(bot git -C "$R" commit-tree "$(git -C "$R" rev-parse 'side^{tree}')" -p side -m "fix: bot on an early origin branch")
git -C "$R" update-ref refs/remotes/origin/early "$EARLY"
run --name t4
[ "$RC" -eq 0 ] || fail "unrewritten behind: exit $RC: $OUT"
case "$OUT" in *"left out: origin/side ($SIDEO) has commits the local side"*) ;; *) fail "unrewritten behind: origin/side not left out: $OUT" ;; esac
case "$OUT" in *"left out: origin/early exists only on origin with commits no local branch has"*) ;; *) fail "origin-only early fork: not listed: $OUT" ;; esac

# J. a --map pattern with glob characters is written to the mailmap as given, not expanded against the repository
fresh; printf 'q\n' > "$R/q@x"; run --name t5 --map '*@x'
grep -qF '<*@x>' "$R/tmp/history-rewrite-t5/mailmap" || fail "glob map: expanded: $(cat "$R/tmp/history-rewrite-t5/mailmap" 2>&1)"

# K. main and tag v0.2.0 fail to move during the real run (a reference-transaction hook refuses them, as a ref that
# moved since the mirror would): both are skipped and left out of the push plan; dev is still pushed
fresh
printf '#!/bin/sh\n[ "$1" = prepared ] || exit 0\ngrep -qE " refs/(heads/main|tags/v0.2.0)$" && exit 1\nexit 0\n' > "$FX/hooks/reference-transaction"
chmod +x "$FX/hooks/reference-transaction"
GIT_ALLOW_PROTECTED=1 run --execute --rewrite-history
rm -f "$FX/hooks/reference-transaction"
[ "$RC" -eq 0 ] || fail "not moved: exit $RC: $OUT"
case "$OUT" in *"skip: main moved since the mirror"*) ;; *) fail "not moved: main not skipped: $OUT" ;; esac
case "$OUT" in *"left out: main was not moved by the run"*) ;; *) fail "not moved: main not left out: $OUT" ;; esac
case "$OUT" in *"left out: refs/tags/v0.2.0 was not moved by the run"*) ;; *) fail "not moved: tag not left out: $OUT" ;; esac
grep -qE '^  GIT_ALLOW_PROTECTED=1 git -C .* push --force-with-lease=refs/heads/dev:[0-9a-f]{40} .* dev$' <<<"$OUT" || fail "not moved: dev push line wrong: $OUT"

# L. main checked out in a worktree: its push is its own line, after its reset line; the protected line has dev and the tag
fresh; git -C "$R" worktree add -q "$FX/wtmain" main; run --name t6
[ "$RC" -eq 0 ] || fail "main in worktree: exit $RC: $OUT"
grep -qE "^  after the reset line for main succeeds: GIT_ALLOW_PROTECTED=1 git -C .* push --force-with-lease=refs/heads/main:[0-9a-f]{40} .* refs/heads/main$" <<<"$OUT" || fail "main in worktree: no own push line: $OUT"
grep -qE '^  GIT_ALLOW_PROTECTED=1 git -C .* push .* dev refs/tags/v0.2.0$' <<<"$OUT" || fail "main in worktree: protected line wrong: $OUT"

# M. main checked out in a worktree but left unchanged by the rewrite (it predates the bad commit): no push line for it
fresh; FIRST=$(git -C "$R" rev-parse side); git -C "$R" branch -f main "$FIRST"; git -C "$FX/origin.git" update-ref refs/heads/main "$FIRST"
git -C "$R" fetch -q origin; git -C "$R" worktree add -q "$FX/wtmain" main; run --name t7
[ "$RC" -eq 0 ] || fail "unchanged main in worktree: exit $RC: $OUT"
case "$OUT" in *"after the reset line for main"*) fail "unchanged main in worktree: push line printed: $OUT" ;; esac

# C. one flag only: exit 2; an existing backup: exit 1
fresh; S0=$(state)
GIT_ALLOW_PROTECTED=1 run --execute; [ "$RC" -eq 2 ] || fail "--execute alone: exit $RC"
GIT_ALLOW_PROTECTED=1 run --rewrite-history; [ "$RC" -eq 2 ] || fail "--rewrite-history alone: exit $RC"
mkdir -p "$FX/backup.git"; GIT_ALLOW_PROTECTED=1 run --execute --rewrite-history
[ "$RC" -eq 1 ] || fail "existing backup: exit $RC"
case "$OUT" in *"backup $FX/backup.git exists"*) ;; *) fail "existing backup: $OUT" ;; esac
[ "$(state)" = "$S0" ] || fail "refusals: the repository changed"

rm -rf "$FX"
[ "$fails" -eq 0 ] && echo PASS || { echo "$fails failure(s)"; exit 1; }

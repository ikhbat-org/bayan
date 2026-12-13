#!/usr/bin/env bash
# Recurring cleanup (written 2026-11-02, after spec 015 prep left 184 worktrees behind): removes every worktree whose
# work dev already holds, then its branch. The targets are computed at run time, so the script is re-run whenever the
# backlog grows again.
# A worktree is removed when:
#   - its branch tip is in dev (a detached one: its HEAD is in dev);
#   - its branch or HEAD has not moved in the last $CLEANUP_RECENT_HOURS hours (default 24), so a worktree just cut from
#     dev for new work, whose tip is still a dev commit, is kept;
#   - it is not locked, not the worktree this runs from, not on dev, and has no modified or untracked files;
#   - no process has its cwd or an open file inside it (one lsof snapshot for the list, a fresh one right before each
#     removal; when lsof gives nothing, every worktree is kept);
#   - no rebase, merge, cherry-pick, revert, sequencer run or bisect is in progress in it.
# A `git status` that fails keeps the worktree (fail closed). Untracked files are always listed, whatever
# status.showUntrackedFiles says (normal: an ignored directory shows as one entry, so the build-output match below holds).
# `git worktree remove` also deletes ignored files. Build output (bin/, obj/, __pycache__/, .DS_Store) goes with
# --execute; any other ignored content (a tmp/ of test runs, TestResults/, say) also needs --delete-worktree-scratch.
# --into <branch> (repeatable) counts work held by that branch as merged too (e.g. a feature branch that collects task
# branches before it reaches dev); dev is always a target. Only the worktree goes then: the branch stays until dev holds
# it (Neon review 2026-12-08: the target can still be reset or dropped, and a branch costs nothing against the worktree
# cap). Branches are deleted only with -d, when dev holds them. A target's own worktree is never removed.
# --patches-in-dev also counts a worktree whose every commit dev holds as a patch (`git cherry dev <tip>` lists no '+':
# squashed, cherry-picked or rebased in) and that has no merge commit dev lacks (`git cherry` cannot see a merge's own
# changes). Only the worktree goes; the branch stays (`git branch -d` would refuse it).
# `git worktree prune` is never run: a gone worktree is listed, and pruning it is the owner's call.
# Dry run by default. --execute / -e acts.
set -euo pipefail

execute=0; scratch=0; patches=0; targets=(dev)
while [ $# -gt 0 ]; do
  case "$1" in
    --execute|-e) execute=1 ;;
    --delete-worktree-scratch) scratch=1 ;;
    --patches-in-dev) patches=1 ;;
    --into)
      [ $# -ge 2 ] || { printf -- '--into needs a branch\n'; exit 2; }
      git rev-parse -q --verify "refs/heads/$2" >/dev/null || { printf 'no such branch: %s\n' "$2"; exit 2; }
      targets+=("$2"); shift ;;
    *) printf 'unknown flag: %s\n' "$1"; exit 2 ;;
  esac
  shift
done
is_target() { local t; for t in "${targets[@]}"; do [ "$t" = "$1" ] && return 0; done; return 1; }
# held_by TIP: the first target whose tip holds TIP, empty when none does.
held_by() { local t c; for t in "${targets[@]}"; do
  git merge-base --is-ancestor "$1" "refs/heads/$t" 2>/dev/null && { printf '%s' "$t"; return 0; }; done
  # --patches-in-dev: every commit's patch is in dev (`git cherry` lists no '+'), as after a squash, cherry-pick or rebase.
  [ $patches -eq 1 ] || return 0
  # `git cherry` skips merge commits, so a merge's own changes (a conflict resolution) would count as in dev: refuse.
  [ -z "$(git rev-list --merges -n1 "refs/heads/dev..$1" 2>/dev/null)" ] || return 0
  c="$(git cherry refs/heads/dev "$1" 2>/dev/null)" || return 0
  grep -q '^+' <<<"$c" || printf 'dev-patches'; return 0; }
repo="$(git rev-parse --show-toplevel)"
cd "$repo"
failed=0; removed=0; kept=0; held=0; would=0; gone=0
recent=$(( $(date +%s) - ${CLEANUP_RECENT_HOURS:-24} * 3600 ))

if [ "$(git branch --show-current)" != "dev" ]; then
  printf 'refuse: check out dev first (on %s).\n' "$(git branch --show-current)"; exit 1
fi
main="$(git rev-parse --path-format=absolute --git-common-dir)"; main="${main%/.git}"

# Every path a process has open or as its cwd. CLEANUP_LSOF replaces the command (tests).
snapshot() { open_paths="$(${CLEANUP_LSOF:-lsof} -n -P -Fn 2>/dev/null | sed -n 's/^n//p' || true)"; }
snapshot
# busy WT: some open path is WT or under it. Unknown (empty snapshot) counts as busy.
busy() { local w="$1"
  [ -z "$open_paths" ] && return 0
  # lsof prints a backslash as \\: write the path the same way. (Other bytes it may escape are kept out by plain_path.)
  w="${w//\\/\\\\}"
  # A here-string, not a pipe: awk exits at the first hit, and under pipefail the writer's SIGPIPE would read as "not busy".
  # The path goes through ENVIRON: awk -v would read backslashes in it as escapes.
  BUSY_WT="$w" awk 'BEGIN { w = ENVIRON["BUSY_WT"] } $0 == w || index($0, w "/") == 1 { f = 1; exit } END { exit !f }' \
    <<<"$open_paths"; }
# plain_path WT: WT is printable ASCII only. lsof escapes control characters always, and bytes above 0x7F under a C
# locale (cron, launchd), so such a path cannot be matched against its output.
plain_path() { ! LC_ALL=C grep -q '[^ -~]' <<<"$1"; }
# in_progress WT: the name of a git operation paused in WT, empty when none; "unreadable" when the git dir is.
in_progress() { local gd f
  gd="$(git -C "$1" rev-parse --absolute-git-dir 2>/dev/null)" || { printf unreadable; return 0; }
  for f in rebase-merge rebase-apply MERGE_HEAD CHERRY_PICK_HEAD REVERT_HEAD sequencer BISECT_LOG; do
    [ -e "$gd/$f" ] && { printf '%s' "$f"; return 0; }; done; return 0; }

# reflog_time WT REF: the time of REF's newest reflog entry (not its commit's date), empty when it has none.
reflog_time() { git -C "$1" log -g -1 --date=unix --format=%gd "$2" 2>/dev/null | sed -n 's/.*@{\([0-9]*\)}$/\1/p' || true; }
# last_moved WT BRANCH: the newest of the branch's reflog, the worktree's HEAD reflog (a fresh `git worktree add` of an old
# branch moves only HEAD) and the tip commit; empty when none of them can be read.
last_moved() {
  local t best="" ref
  for ref in ${2:+"refs/heads/$2"} HEAD; do
    t="$(reflog_time "$1" "$ref")"; [ -n "$t" ] && { [ -z "$best" ] || [ "$t" -gt "$best" ]; } && best="$t"
  done
  t="$(git -C "$1" log -1 --format=%ct HEAD 2>/dev/null || true)"
  [ -n "$t" ] && { [ -z "$best" ] || [ "$t" -gt "$best" ]; } && best="$t"
  printf '%s' "$best"
}

printf '== worktrees whose work %s holds\n' "${targets[*]}"
while IFS=$'\037' read -r wt br locked; do  # not a tab: IFS whitespace merges an empty branch away
  # The main worktree, the one this runs from and dev itself are never targets.
  [ "$wt" = "$main" ] || [ "$wt" = "$repo" ] || { [ -n "$br" ] && is_target "$br"; } && continue
  rel="${wt#"$main"/}"; label="${br:-detached}"
  if [ ! -d "$wt" ]; then
    printf 'skip:  %s is gone (its record stays; check it, then `git worktree prune` drops it)\n' "$rel"
    gone=$((gone+1)); continue
  fi
  if [ "$locked" = 1 ]; then printf 'keep:  %s (locked)\n' "$rel"; kept=$((kept+1)); continue; fi
  # main is an ancestor of dev, so a release checkout looks merged; it and its branch are never removed.
  case "$br" in main|master) printf 'keep:  %s (%s is long-lived)\n' "$rel" "$br"; kept=$((kept+1)); continue ;; esac
  if [ -n "$br" ]; then tip="refs/heads/$br"
  elif ! tip="$(git -C "$wt" rev-parse HEAD 2>/dev/null)"; then
    printf 'keep:  %s (HEAD unreadable)\n' "$rel"; kept=$((kept+1)); continue
  fi
  into="$(held_by "$tip")"
  if [ -z "$into" ]; then
    printf 'keep:  %s (%s not in %s)\n' "$rel" "$label" "${targets[*]}"; kept=$((kept+1)); continue
  fi
  moved="$(last_moved "$wt" "$br")"
  if [ -z "$moved" ]; then printf 'keep:  %s (when it last moved is unreadable)\n' "$rel"; kept=$((kept+1)); continue; fi
  if [ "$moved" -gt "$recent" ]; then
    printf 'keep:  %s (%s moved in the last %sh)\n' "$rel" "$label" "${CLEANUP_RECENT_HOURS:-24}"; kept=$((kept+1)); continue
  fi
  op="$(in_progress "$wt")"
  if [ -n "$op" ]; then printf 'keep:  %s (git operation in progress: %s)\n' "$rel" "$op"; kept=$((kept+1)); continue; fi
  if ! st="$(git -C "$wt" status --porcelain --untracked-files=normal --ignore-submodules=none 2>/dev/null)"; then
    printf 'keep:  %s (git status failed)\n' "$rel"; kept=$((kept+1)); continue
  fi
  if [ -n "$st" ]; then printf 'keep:  %s (modified or untracked files)\n' "$rel"; kept=$((kept+1)); continue; fi
  if ! ign="$(git -C "$wt" status --porcelain --untracked-files=normal --ignored --ignore-submodules=none 2>/dev/null)"; then
    printf 'keep:  %s (git status --ignored failed)\n' "$rel"; kept=$((kept+1)); continue
  fi
  other="$(printf '%s\n' "$ign" | sed -n 's/^!! //p' | grep -Ev '(^|/)(bin|obj|__pycache__)/$|(^|/)\.DS_Store$' || true)"
  if [ -n "$other" ] && [ $scratch -eq 0 ]; then
    n="$(printf '%s\n' "$other" | wc -l | tr -d ' ')"; more=""; [ "$n" -le 3 ] || more="(+$((n-3)) more) "
    printf 'hold:  %s (ignored files beyond build output: %s%s; needs --delete-worktree-scratch)\n' \
      "$rel" "$(printf '%s\n' "$other" | head -3 | tr '\n' ' ')" "$more"; held=$((held+1))
    continue
  fi
  if ! plain_path "$wt"; then
    printf 'keep:  %s (its path has characters beyond printable ASCII; the open-files check cannot match it)\n' "$rel"
    kept=$((kept+1)); continue
  fi
  if busy "$wt"; then
    if [ -z "$open_paths" ]; then printf 'keep:  %s (open-files check gave nothing; is lsof there?)\n' "$rel"
    else printf 'keep:  %s (a process has it as cwd or holds a file in it)\n' "$rel"; fi
    kept=$((kept+1)); continue
  fi
  if [ $execute -eq 0 ]; then
    printf 'would: git worktree remove %s\n' "$rel"; would=$((would+1))
    if [ -n "$br" ]; then
      if [ "$into" = dev ]; then printf 'would: git branch -d %s (in dev)\n' "$br"
      elif [ "$into" = dev-patches ]; then printf 'would: keep branch %s (its patches are in dev, its commits are not)\n' "$br"
      else printf 'would: keep branch %s (in %s, not yet in dev)\n' "$br" "$into"; fi
    fi
    continue
  fi
  # The first snapshot can be minutes old by now: take a fresh one, and keep the worktree if anything opened it since.
  snapshot
  if busy "$wt"; then
    if [ -z "$open_paths" ]; then printf 'keep:  %s (open-files check gave nothing; is lsof there?)\n' "$rel"
    else printf 'keep:  %s (a process opened it during the run)\n' "$rel"; fi
    kept=$((kept+1)); continue
  fi
  if ! git worktree remove "$wt"; then printf '  refused: %s (git said why above). Left alone.\n' "$rel"; failed=1; continue; fi
  printf 'removed: %s\n' "$rel"; removed=$((removed+1))
  if [ -n "$br" ] && [ "$into" = dev ]; then
    git branch -d "$br" || { printf '  refused: branch %s. Left alone.\n' "$br"; failed=1; }
  elif [ -n "$br" ] && [ "$into" = dev-patches ]; then printf '  kept branch %s (its patches are in dev, its commits are not)\n' "$br"
  elif [ -n "$br" ]; then printf '  kept branch %s (in %s, not yet in dev)\n' "$br" "$into"
  fi
done < <(git worktree list --porcelain | awk '
  function out() { if (w != "") print w "\037" b "\037" l; w = ""; b = ""; l = 0 }
  /^worktree /{out(); w = substr($0, 10)} /^branch /{b = substr($0, 19)} /^locked/{l = 1} END{out()}')

if [ $execute -eq 1 ]; then done_word="removed $removed"; else done_word="would remove $would"; fi
printf '\n%s, kept %s, held for --delete-worktree-scratch %s, gone %s; %s worktrees remain\n' \
  "$done_word" "$kept" "$held" "$gone" "$(git worktree list | wc -l | tr -d ' ')"
if [ $execute -eq 1 ] && [ $failed -eq 1 ]; then exit 1; fi
exit 0

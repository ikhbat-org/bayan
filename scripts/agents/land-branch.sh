#!/usr/bin/env bash
# Lands one worker branch into dev; scripts/agents/land-queue.sh runs it for each queue entry.
#   scripts/agents/land-branch.sh <worker-id> <host> <clone> <cause-sha> "<merge message>"
# Steps, in the worker's worktree (found by `git worktree list`, branch worker/<id>):
#   1. merge dev (rerere off). Conflicts it resolves: runtime version (scripts/agents/resolve-rtver.sh); generated
#      files take dev's side and are regenerated (FREEZE.tsv, bootstrap/, diagdocs.byn, runtime.byn, DIAGNOSTICS.md);
#      CHANGELOG.md, docs/bayan-progress-log.md and docs/bayan-questions.md keep both sides. Anything else aborts the merge.
#   2. golden with --update on <host> (scripts/hosts/run.sh), then a commit of the changed expected files naming <cause-sha>.
#   2b. the leak-shape gate on <host> (run.sh step leakshapes, scripts/hardening/sanitize.sh --leak-shapes): LeakSanitizer over
#      run/leak-shape-*, any byte not in scripts/hardening/leak-shape-gaps.tsv fails the landing; where LeakSanitizer cannot
#      run (not Linux, no ASan in the C compiler) it prints `leak-shapes: skipped ...` and the landing goes on.
#   3. bootstrap regen on REGEN_HOST/REGEN_CLONE (default <host>/<clone>). Only a landing regenerates; workers never do.
#   4. if dev moved meanwhile: merge it again and regen again (the --no-ff merge must be treesame to the branch).
#   5. golden-commit-check dev..HEAD, then `git merge --no-ff worker/<id>` in the main checkout (which must be on dev).
# A host whose env-check refuses (disk floor, memory) is retried LANDQ_ENV_TRIES times (3), LANDQ_ENV_WAIT s apart (300);
# on a disk-floor refusal, finished test clones on that host are pruned before each retry.
# Output: progress lines; the last line is `LANDED <dev sha>` (exit 0) or `FAIL: <reason>` (exit 1), the reason being
# `CONFLICT <file>`, `GOLDEN FAILED`, `LEAK SHAPES FAILED`, `REGEN FAILED`, `DISK FLOOR on <host>`, ... Nothing is pushed.
# Overrides (tests): LANDQ_WORKTREE, LANDQ_RUN_SH (default the worktree's scripts/hosts/run.sh), LANDQ_SELECTORS
# (default "run/ diag/ emit/ emit-c/"), LANDQ_JOBS (6).
# Shell, not a Bayān program in tools/ (decision 012 §1): it drives git and ssh around a tree that may not build yet,
# so the landing must not depend on the compiler it lands. The body is one function, read whole before it runs,
# because the merge into dev rewrites this file under a running bash.
set -uo pipefail

land_branch() {
  [ $# -eq 5 ] || { echo "usage: scripts/agents/land-branch.sh <worker-id> <host> <clone> <cause-sha> \"<msg>\"" >&2; exit 2; }
  local id=$1 host=$2 clone=$3 cause=$4 msg=$5
  local here; here="$(cd "$(dirname "$0")" && pwd)"
  local common; common="$(cd "$(git rev-parse --git-common-dir)" && pwd)" || exit 2
  local main; main="$(dirname "$common")"
  local wt=${LANDQ_WORKTREE:-}
  [ -n "$wt" ] || wt=$(git worktree list --porcelain | awk -v b="refs/heads/worker/$id" '/^worktree /{p=substr($0,10)} $0=="branch " b {print p; exit}')
  [ -n "$wt" ] || wt="$HOME/.pi/workers/worktrees/bayan-$id"
  fail() { echo "FAIL: $*"; exit 1; }
  G() { git -c core.hooksPath=/dev/null -c rerere.enabled=false "$@"; }
  # abort_merge: back out a stopped merge and any half-resolved file (the tree was clean before: checked below)
  abort_merge() { G merge --abort > /dev/null 2>&1; git reset -q --hard HEAD; }
  echo "== $(date '+%F %T') land $id from $wt"
  cd "$wt" 2> /dev/null || fail "NO WORKTREE $wt"
  [ "$(git symbolic-ref --short HEAD 2> /dev/null)" = "worker/$id" ] || fail "WORKTREE NOT ON worker/$id"
  [ "$(git -C "$main" symbolic-ref --short HEAD 2> /dev/null)" = dev ] || fail "MAIN CHECKOUT NOT ON dev ($main)"
  [ -z "$(git status --porcelain --untracked-files=no)" ] || fail "DIRTY worktree"
  mkdir -p tmp
  local runsh=${LANDQ_RUN_SH:-scripts/hosts/run.sh}

  merge_dev() {
    G merge -q --no-ff -X diff-algorithm=histogram dev -m "Merge branch 'dev' into worker/$id" && return 0
    local f u; u=$(git diff --name-only --diff-filter=U)
    [ -n "$u" ] || { abort_merge; fail "MERGE FAILED (no conflict; see log)"; }
    if printf '%s\n' "$u" | grep -Eqx 'runtime/bayan-rt.h|runtime/tests/runtime-version.c'; then
      bash "$here/resolve-rtver.sh" "$PWD" "$id" || { abort_merge; fail "CONFLICT runtime version (not only BYN_RUNTIME_VERSION and its rows)"; }
      git add runtime/bayan-rt.h; [ -f runtime/tests/runtime-version.c ] && git add runtime/tests/runtime-version.c
    fi
    while IFS= read -r f; do
      [ -n "$f" ] || continue
      case "$f" in
        (tests/cases/FREEZE.tsv|bootstrap/*|src/driver/diagdocs.byn|src/driver/runtime.byn|docs/DIAGNOSTICS.md)
          git checkout -q --theirs -- "$f" ;;
        (docs/bayan-progress-log.md|CHANGELOG.md|docs/bayan-questions.md)
          awk '/^<<<<<<< /{c=1;next} c&&/^\|\|\|\|\|\|\| /{b=1;next} c&&/^=======$/{b=0;next} c&&/^>>>>>>> /{c=0;b=0;next} !b{print}' "$f" > "$f.land.$$" \
            && cat "$f.land.$$" > "$f"; rm -f "$f.land.$$" ;;
        (*) abort_merge; fail "CONFLICT $f" ;;
      esac
      git add -- "$f"
    done <<EOF
$(git diff --name-only --diff-filter=U)
EOF
    [ -f scripts/selfhost/gen-driver-files.sh ] && { bash scripts/selfhost/gen-driver-files.sh --write > /dev/null 2>&1 || { abort_merge; fail "GEN-DRIVER-FILES FAILED"; }; }
    [ -f scripts/docs/gen-diagnostics.sh ] && bash scripts/docs/gen-diagnostics.sh --write > /dev/null 2>&1
    [ -f scripts/ci/freeze-check.sh ] && bash scripts/ci/freeze-check.sh --write > /dev/null 2>&1
    git add -A src docs 2> /dev/null; [ -f tests/cases/FREEZE.tsv ] && git add tests/cases/FREEZE.tsv
    G commit -q --no-edit || fail "MERGE COMMIT FAILED"
  }

  # onhost <step> <out> <run.sh args...>: runs run.sh, retrying an env-check refusal; returns run.sh's result rc
  onhost() {
    local step=$1 out=$2; shift 2
    local try=1 tries=${LANDQ_ENV_TRIES:-3}
    local ph=$host pc=$clone a prev=""
    for a in "$@"; do
      case "$prev" in (--host) ph=$a ;; (--clone) pc=$a ;; esac
      prev=$a
    done
    while :; do
      bash "$runsh" "$@" > "$out" 2>&1
      grep -aq "^result $step rc=0" "$out" && return 0
      grep -aEq '^env-check: (disk|memory):' "$out" || return 1  # only these pass with time; others fail now
      if [ "$try" -ge "$tries" ]; then
        grep -aq '^env-check: disk' "$out" && fail "DISK FLOOR on ${ph}: $(grep -a '^env-check: disk' "$out" | head -1 | cut -c1-120)"
        fail "ENV-CHECK REFUSED on ${ph}: $(grep -a '^env-check: ' "$out" | head -1 | cut -c1-120)"
      fi
      if grep -aq '^env-check: disk' "$out"; then
        echo "disk floor on ${ph}; pruning finished test clones before retry $try/$tries"
        bash "$runsh" --host "$ph" --clone "$pc" prune > tmp/land-prune.txt 2>&1 || true
        grep -aE '^in-clone: prune: (deleted:|total:)' tmp/land-prune.txt || true
      fi
      echo "env-check refused on the host; retry $try/$tries in ${LANDQ_ENV_WAIT:-300}s"
      try=$((try + 1)); sleep "${LANDQ_ENV_WAIT:-300}"
    done
  }
  regen() {
    local rh=${REGEN_HOST:-$host} rc=${REGEN_CLONE:-$clone}
    if ! onhost regen tmp/land-regen.txt --host "$rh" --clone "$rc" --worktree "$PWD" --commit "chore(bootstrap): regenerate" regen; then
      grep -av "post-quantum\|^\*\*" tmp/land-regen.txt | tail -3
      fail "REGEN FAILED"
    fi
  }

  merge_dev
  # shellcheck disable=SC2086
  if ! onhost golden tmp/land-golden.txt --host "$host" --clone "$clone" --jobs "${LANDQ_JOBS:-6}" --update --worktree "$PWD" golden ${LANDQ_SELECTORS:-run/ diag/ emit/ emit-c/}; then
    grep -av "post-quantum\|^\*\*\|^passed" tmp/land-golden.txt | tail -7
    fail "GOLDEN FAILED"
  fi
  if [ -n "$(git status --porcelain tests/cases)" ]; then
    git status --porcelain tests/cases | head -20
    [ -f scripts/ci/freeze-check.sh ] && bash scripts/ci/freeze-check.sh --write > /dev/null 2>&1
    git add tests/cases && G commit -q -m "test: expected output after merging dev (cause: $cause)" || fail "EXPECTED COMMIT FAILED"
  fi
  if ! onhost leakshapes tmp/land-leakshapes.txt --host "$host" --clone "$clone" leakshapes; then
    grep -a '^leak-shapes\|^  ' tmp/land-leakshapes.txt | tail -12
    fail "LEAK SHAPES FAILED"
  fi
  grep -a '^leak-shapes' tmp/land-leakshapes.txt | grep -av ': running ' | tail -1
  regen
  if ! git merge-base --is-ancestor dev HEAD; then
    echo "dev moved; merging it again and regenerating"
    merge_dev
    regen
  fi
  if [ -f scripts/ci/golden-commit-check.sh ]; then
    bash scripts/ci/golden-commit-check.sh dev..HEAD > tmp/land-gcc.txt 2>&1 || { tail -3 tmp/land-gcc.txt; fail "GOLDEN-COMMIT-CHECK FAILED"; }
  fi
  cd "$main" || fail "NO MAIN CHECKOUT"
  # a git process of an editor or a status call can hold .git/index.lock for a moment (entry 27, 2026-12-19): wait and try again
  local mtry=1 mout
  until mout=$(GIT_ALLOW_PROTECTED=1 git -c rerere.enabled=false merge -q --no-ff "worker/$id" -m "$msg" 2>&1); do
    echo "$mout"
    git merge --abort 2> /dev/null
    grep -q 'index.lock' <<<"$mout" && [ "$mtry" -lt 5 ] || fail "MERGE INTO DEV FAILED"
    echo "index.lock held; merge retry $mtry/4 in 10s"
    mtry=$((mtry + 1)); sleep 10
  done
  [ -z "$mout" ] || echo "$mout"
  echo "LANDED $(git rev-parse dev)"
}

land_branch "$@"; exit $?

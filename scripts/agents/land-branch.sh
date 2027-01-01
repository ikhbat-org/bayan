#!/usr/bin/env bash
# Lands one worker branch into dev; scripts/agents/land-queue.sh runs it for each queue entry.
#   scripts/agents/land-branch.sh <worker-id> <host> <clone> <cause-sha> "<merge message>"
# Steps, in the worker's worktree (found by `git worktree list`, branch worker/<id>):
#   1. merge dev (rerere off). Conflicts it resolves: runtime version (scripts/agents/resolve-rtver.sh); generated
#      files take dev's side and are regenerated (FREEZE.tsv, bootstrap/, diagdocs.byn, runtime.byn, oldcodes.byn, DIAGNOSTICS.md);
#      CHANGELOG.md, docs/bayan-progress-log.md and docs/bayan-questions.md keep both sides. Anything else aborts the merge.
#   2. golden with --update on <host> (scripts/hosts/run.sh), then a commit of the changed expected files naming <cause-sha>.
#   2b. the leak-shape gate, on a side host at the same time as golden (side_host below; on <host> after golden when no side
#      host can run it) (run.sh step leakshapes, scripts/hardening/sanitize.sh --leak-shapes --also): ASan + LeakSanitizer
#      over run/leak-shape-* and the branch's new or changed tests/cases/run/*.byn (changed_run_cases); any ASan report, a
#      leak-shape byte not in scripts/hardening/leak-shape-gaps.tsv or a changed case leaking over its lsan-ratchet.tsv row
#      (0 without one) fails the landing; where LeakSanitizer cannot run (not Linux, no ASan in the C compiler) it prints
#      `leak-shapes: skipped ...` and the landing goes on.
#   2c. the script tests and the Bayan test blocks (run.sh suite --only scripts, --only bayan; LANDQ_BLOCKS=0 skips the blocks).
#   3. bootstrap regen on REGEN_HOST/REGEN_CLONE (default <host>/<clone>). Only a landing regenerates; workers never do.
#   4. if dev moved meanwhile: merge it again and regen again (the --no-ff merge must be treesame to the branch).
#   Scope (step 2 to 3): a branch whose diff against dev touches only docs/, changelog.d/, site/, .github/, scripts/ or *.md
#      (nothing under src/, runtime/, lib/, std/, bootstrap/, tests/) runs the docs check and the script tests (run.sh
#      suite --only docs, --only scripts) instead of golden, leak shapes and regen, and prints why; LANDQ_SCOPE=full forces all.
#   5. golden-commit-check dev..HEAD, then `git merge --no-ff worker/<id>` in the main checkout (which must be on dev).
# A host whose env-check refuses (disk floor, memory) is retried LANDQ_ENV_TRIES times (3), LANDQ_ENV_WAIT s apart (300);
# on a disk-floor refusal, finished test clones on that host are pruned before each retry; a memory refusal waits
# LANDQ_MEM_TRIES times (6). Transient failures retry instead of failing the entry (scripts/agents/land-transient.sh):
# a git merge stopped by .git/index.lock or a ref lock, a run.sh transport failure (ssh exit 255, `Could not resolve host`,
# `Connection reset`, ...: no result line) up to LANDQ_TX_TRIES more times (3), LANDQ_TX_WAIT s apart (20).
# Train (scripts/agents/land-queue.sh with LANDQ_TRAIN=1): `--train <host> <clone>` then a worker id, cause and message per
#   branch. A worktree LANDQ_TRAIN_WT (<main>/tmp/land-train) on branch land/train starts at dev; each worker/<id> is merged
#   --no-ff with its own message in the order given (generated files take dev's side and are regenerated; a runtime-version
#   conflict fails the train), then steps 2 to 5 run once, the expected-file commit naming every cause, and dev fast-forwards
#   to land/train. A `TRAIN-LANDED <worker> <merge sha>` line per branch precedes `LANDED`.
# Output: progress lines; the last line is `LANDED <dev sha>` (exit 0) or `FAIL: <reason>` (exit 1), the reason being
# `CONFLICT <file>`, `GOLDEN FAILED`, `LEAK SHAPES FAILED`, `REGEN FAILED`, `DISK FLOOR on <host>`, ... Nothing is pushed.
# Overrides (tests): LANDQ_WORKTREE, LANDQ_RUN_SH (default the worktree's scripts/hosts/run.sh), LANDQ_SELECTORS
# (default "run/ diag/ emit/ emit-c/"), LANDQ_JOBS (6).
# Shell, not a Bayān program in tools/ (decision 012 §1): it drives git and ssh around a tree that may not build yet,
# so the landing must not depend on the compiler it lands. The body is one function, read whole before it runs,
# because the merge into dev rewrites this file under a running bash.
set -uo pipefail

land_branch() {
  local usage="usage: scripts/agents/land-branch.sh <worker-id> <host> <clone> <cause-sha> \"<msg>\" | --train <host> <clone> <worker-id> <cause-sha> \"<msg>\"..."
  local train=0 id host clone cause msg tw=() tc=() tm=()
  if [ "${1:-}" = --train ]; then
    shift
    [ $# -ge 5 ] && [ $((($# - 2) % 3)) -eq 0 ] || { echo "$usage" >&2; exit 2; }
    train=1 host=$1 clone=$2 id=train msg=""; shift 2
    while [ $# -gt 0 ]; do tw+=("$1"); tc+=("$2"); tm+=("$3"); shift 3; done
    cause="${tc[*]}"
  else
    [ $# -eq 5 ] || { echo "$usage" >&2; exit 2; }
    id=$1 host=$2 clone=$3 cause=$4 msg=$5
  fi
  local here; here="$(cd "$(dirname "$0")" && pwd)"
  local common; common="$(cd "$(git rev-parse --git-common-dir)" && pwd)" || exit 2
  local main; main="$(dirname "$common")"
  local wt=${LANDQ_WORKTREE:-}
  if [ $train = 1 ]; then wt=${LANDQ_TRAIN_WT:-$main/tmp/land-train}
  else
    [ -n "$wt" ] || wt=$(git worktree list --porcelain | awk -v b="refs/heads/worker/$id" '/^worktree /{p=substr($0,10)} $0=="branch " b {print p; exit}')
    [ -n "$wt" ] || wt="$HOME/.pi/workers/worktrees/bayan-$id"
  fi
  local side_pid=""
  # fail waits for a step still running on the side host, so no run.sh outlives the landing
  fail() { [ -n "$side_pid" ] && wait "$side_pid" 2> /dev/null; echo "FAIL: $*"; exit 1; }
  G() { git -c core.hooksPath=/dev/null -c rerere.enabled=false "$@"; }
  # shellcheck source=scripts/agents/land-transient.sh
  . "$here/land-transient.sh" || fail "NO land-transient.sh"
  # abort_merge: back out a stopped merge and any half-resolved file (the tree was clean before: checked below)
  abort_merge() { G merge --abort > /dev/null 2>&1; git reset -q --hard HEAD; }
  [ "$(git -C "$main" symbolic-ref --short HEAD 2> /dev/null)" = dev ] || fail "MAIN CHECKOUT NOT ON dev ($main)"
  rm_train_wt() {
    [ -n "${_train_wt:-}" ] || return 0
    chmod -R u+w "$_train_wt" 2>/dev/null || true
    git -C "$_train_main" worktree remove --force "$_train_wt" > /dev/null 2>&1 || rm -rf "$_train_wt"
    git -C "$_train_main" worktree prune
  }
  if [ $train = 1 ]; then
    echo "== $(date '+%F %T') land train ${tw[*]} in $wt (branch land/train from dev)"
    local w
    for w in "${tw[@]}"; do git -C "$main" rev-parse -q --verify "refs/heads/worker/$w" > /dev/null || fail "NO BRANCH worker/$w"; done
    _train_main="$main"
    _train_wt="$wt"
    rm_train_wt
    G -C "$main" worktree add -q -B land/train "$wt" dev > /dev/null 2>&1 || fail "TRAIN WORKTREE FAILED ($wt)"
    trap 'cd "$_train_main" 2>/dev/null || true; rm_train_wt' EXIT
    cd "$wt" || fail "NO WORKTREE $wt"
  else
    echo "== $(date '+%F %T') land $id from $wt"
    cd "$wt" 2> /dev/null || fail "NO WORKTREE $wt"
    [ "$(git symbolic-ref --short HEAD 2> /dev/null)" = "worker/$id" ] || fail "WORKTREE NOT ON worker/$id"
    [ -z "$(git status --porcelain --untracked-files=no)" ] || fail "DIRTY worktree"
  fi
  mkdir -p tmp
  local runsh=${LANDQ_RUN_SH:-scripts/hosts/run.sh}

  # merge_ref <ref> <msg> <side>: merge <ref> (rerere off) resolving the known conflicts; generated files take <side>
  # (theirs: dev merged into the branch; ours: a worker branch merged into the train, which sits on dev) and are regenerated
  merge_ref() {
    local ref=$1 mmsg=$2 gside=$3 f u mo mtry=1
    while :; do
      mo=$(G merge -q --no-ff -X diff-algorithm=histogram "$ref" -m "$mmsg" 2>&1) && { [ -z "$mo" ] || echo "$mo"; return 0; }
      echo "$mo"
      [ -z "$(git diff --name-only --diff-filter=U)" ] && transient "$mo" && [ "$mtry" -le "${LANDQ_TX_TRIES:-3}" ] || break
      abort_merge; echo "transient: merging $ref; retry $mtry/${LANDQ_TX_TRIES:-3} in ${LANDQ_TX_WAIT:-20}s"
      mtry=$((mtry + 1)); sleep "${LANDQ_TX_WAIT:-20}"
    done
    u=$(git diff --name-only --diff-filter=U)
    [ -n "$u" ] || { abort_merge; fail "MERGE FAILED (no conflict; see log)"; }
    if printf '%s\n' "$u" | grep -Eqx 'runtime/bayan-rt.h|runtime/tests/runtime-version.c'; then
      # resolve-rtver.sh takes ours as the branch: a train (ours = dev) leaves this to the one-by-one landing
      [ "$gside" = theirs ] || { abort_merge; fail "CONFLICT runtime version in the train ($ref)"; }
      bash "$here/resolve-rtver.sh" "$PWD" "$id" || { abort_merge; fail "CONFLICT runtime version (not only BYN_RUNTIME_VERSION and its rows)"; }
      git add runtime/bayan-rt.h; [ -f runtime/tests/runtime-version.c ] && git add runtime/tests/runtime-version.c
    fi
    while IFS= read -r f; do
      [ -n "$f" ] || continue
      case "$f" in
        (tests/cases/FREEZE.tsv|bootstrap/*|src/driver/diagdocs.byn|src/driver/runtime.byn|src/driver/oldcodes.byn|docs/DIAGNOSTICS.md)
          git checkout -q "--$gside" -- "$f" ;;
        (docs/bayan-progress-log.md|CHANGELOG.md|docs/bayan-questions.md)
          awk '/^<<<<<<< /{c=1;next} c&&/^\|\|\|\|\|\|\| /{b=1;next} c&&/^=======$/{b=0;next} c&&/^>>>>>>> /{c=0;b=0;next} !b{print}' "$f" > "$f.land.$$" \
            && cat "$f.land.$$" > "$f"; rm -f "$f.land.$$" ;;
        (*) abort_merge; fail "CONFLICT $f$([ $train = 1 ] && echo " (train, merging $ref)")" ;;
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

  # onhost <step> <out> <run.sh args...>: runs run.sh, retrying an env-check refusal or a transport failure; 0 when the
  # step passed and run.sh exited 0 (a golden whose changes did not come back is no pass)
  onhost() {
    local step=$1 out=$2; shift 2
    local try=1 tries=${LANDQ_ENV_TRIES:-3} mtries=${LANDQ_MEM_TRIES:-6} ttry=1 rc
    local ph=$host pc=$clone a prev=""
    for a in "$@"; do
      case "$prev" in (--host) ph=$a ;; (--clone) pc=$a ;; esac
      prev=$a
    done
    while :; do
      bash "$runsh" "$@" > "$out" 2>&1; rc=$?
      [ $rc -eq 0 ] && grep -aq "^result $step rc=0" "$out" && return 0
      if host_transient "$rc" "$out"; then
        [ "$ttry" -le "${LANDQ_TX_TRIES:-3}" ] || fail "HOST UNREACHABLE ${ph}: $(grep -aE "$LAND_TRANSIENT_RE|^run.sh: |^host_up: " "$out" | head -1 | cut -c1-120)"
        echo "transient: run.sh $step on ${ph}: $(grep -aE "$LAND_TRANSIENT_RE|^run.sh: |^host_up: " "$out" | head -1 | cut -c1-120); retry $ttry/${LANDQ_TX_TRIES:-3} in ${LANDQ_TX_WAIT:-20}s"
        ttry=$((ttry + 1)); sleep "${LANDQ_TX_WAIT:-20}"; continue
      fi
      grep -aEq '^env-check: (disk|memory):' "$out" || return 1  # only these pass with time; others fail now
      grep -aq '^env-check: memory:' "$out" && tries=$mtries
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

  # scope_of: `docs <n>` when every path the branch changes against dev is docs or scripts (docs/, changelog.d/, site/,
  # .github/, scripts/, *.md; nothing under src/, runtime/, lib/, std/, bootstrap/, tests/), else `full <first such path>`
  scope_of() {
    local p n=0
    while IFS= read -r p; do
      [ -n "$p" ] || continue
      n=$((n + 1))
      case "$p" in
        (src/*|runtime/*|lib/*|std/*|bootstrap/*|tests/*) echo "full $p"; return ;;
        (docs/*|changelog.d/*|site/*|.github/*|scripts/*|*.md) ;;
        (*) echo "full $p"; return ;;
      esac
    done <<EOF
$(git diff --name-only dev HEAD)
EOF
    if [ $n -gt 0 ]; then echo "docs $n"; else echo "full (no change against dev)"; fi
  }
  # The side host: the first of LANDQ_SIDE_HOSTS ("wp1 bayan-test01"; wlt1 has no cc) that is not the golden host. It runs
  # leak shapes (or the docs check) at the same time as golden (or the script tests) on its own clone LANDQ_SIDE_CLONE
  # (land-side), bayan-test01 with 2 jobs. It does not wait for memory or retry the transport: when it cannot run the step
  # (env-check, unreachable), the step runs on the golden host afterwards. LANDQ_SIDE_HOSTS="" runs everything there.
  side_host() {
    local h
    for h in ${LANDQ_SIDE_HOSTS-wp1 bayan-test01}; do [ "$h" != "$host" ] && { echo "$h"; return; }; done
  }
  # side_start <step> <out> <step args...>: runs the step on the side host in the background (side_pid); 1 with no side host
  side_start() {
    local step=$1 out=$2 sh; shift 2
    sh=$(side_host); [ -n "$sh" ] || return 1
    local sj=4; [ "$sh" = bayan-test01 ] && sj=2
    echo "side: $step on $sh (clone ${LANDQ_SIDE_CLONE:-land-side}) while the golden host works"
    rm -f "$out"
    ( LANDQ_ENV_TRIES=1 LANDQ_MEM_TRIES=1 LANDQ_TX_TRIES=0
      onhost "$step" "$out" --host "$sh" --clone "${LANDQ_SIDE_CLONE:-land-side}" --jobs "$sj" "$step" "$@" ) > "$out.side" 2>&1 &
    side_pid=$!
  }
  # side_wait <step> <out>: 0 passed, 1 the step failed, 2 the side host could not run it (run it on the golden host)
  side_wait() {
    local step=$1 out=$2 rc
    wait "$side_pid"; rc=$?; side_pid=""
    grep -av '^FAIL: ' "$out.side" | sed 's/^/side: /'
    [ $rc -eq 0 ] && return 0
    if [ -f "$out" ] && grep -aq "^result $step rc=[1-9]" "$out" && ! grep -aq '^env-check: ' "$out"; then return 1; fi
    echo "side: the side host could not run $step ($(sed -n 's/^FAIL: //p' "$out.side" | tail -1 | cut -c1-100)); running it on $host"
    return 2
  }
  # changed_run_cases: the run/<name> selectors of the tests/cases/run/*.byn this landing adds or changes against dev
  changed_run_cases() {
    git diff --name-only --diff-filter=AM dev...HEAD -- 'tests/cases/run/*.byn' 2>/dev/null \
      | sed -n 's|^tests/cases/run/\(.*\)\.byn$|run/\1|p'
  }
  leakshapes_here() {
    # shellcheck disable=SC2046
    onhost leakshapes tmp/land-leakshapes.txt --host "$host" --clone "$clone" leakshapes $(changed_run_cases)
  }
  test_full() {
    local srun=0 src=0 before; before=$(git rev-parse HEAD)
    # shellcheck disable=SC2046
    side_start leakshapes tmp/land-leakshapes.txt $(changed_run_cases) && srun=1
    # shellcheck disable=SC2086
    if ! onhost golden tmp/land-golden.txt --host "$host" --clone "$clone" --jobs "${LANDQ_JOBS:-6}" --update --worktree "$PWD" golden ${LANDQ_SELECTORS:-run/ diag/ emit/ emit-c/}; then
      grep -av "post-quantum\|^\*\*\|^passed" tmp/land-golden.txt | tail -7
      fail "GOLDEN FAILED"
    fi
    if [ -n "$(git status --porcelain tests/cases)" ]; then
      git status --porcelain tests/cases | head -20
      [ -f scripts/ci/freeze-check.sh ] && bash scripts/ci/freeze-check.sh --write > /dev/null 2>&1
      git add tests/cases && G commit -q -m "test: expected output after $([ $train = 1 ] && echo "the merge train" || echo "merging dev") (cause: $cause)" || fail "EXPECTED COMMIT FAILED"
    fi
    # the script tests (which carry the docs check) catch generated files that golden cannot see, such as
    # src/semantics/stdsource.byn after a lib/std edit (train 65..66 landed with it stale, 2026-12-20)
    if ! onhost suite tmp/land-scripts.txt --host "$host" --clone "$clone" --jobs "${LANDQ_JOBS:-6}" suite --only scripts; then
      grep -av "post-quantum\|^\*\*" tmp/land-scripts.txt | tail -7
      fail "SCRIPT TESTS FAILED"
    fi
    # the Bayan test blocks (src/ and lib/): golden runs only LANDQ_SELECTORS, and three blocks fell behind dev unseen
    # (2026-12-20: a lint count, a released temporary, a lambda the checker now rejects), one of them the diag-json cases
    if [ "${LANDQ_BLOCKS:-1}" = 1 ] && ! onhost suite tmp/land-blocks.txt --host "$host" --clone "$clone" --jobs "${LANDQ_JOBS:-6}" suite --only bayan; then
      grep -av "post-quantum\|^\*\*" tmp/land-blocks.txt | grep -a "✗\|FAIL\|log:" | tail -12
      fail "TEST BLOCKS FAILED"
    fi
    if [ $srun = 1 ]; then side_wait leakshapes tmp/land-leakshapes.txt; src=$?; else src=2; fi
    # the side ran before golden's expected-file commit: a failure then may be an expected output that commit fixes
    if [ $src = 1 ] && [ "$(git rev-parse HEAD)" != "$before" ]; then
      echo "side: leak shapes failed on the commit before the expected-file update; running it again on $host"; src=2
    fi
    [ $src = 2 ] && { leakshapes_here; src=$?; }
    if [ $src != 0 ]; then
      grep -a '^leak-shapes\|^  ' tmp/land-leakshapes.txt | tail -12
      fail "LEAK SHAPES FAILED"
    fi
    grep -a '^leak-shapes' tmp/land-leakshapes.txt | grep -av ': running ' | tail -1
  }
  # test_docs: the docs check (side host) and the script tests (golden host) instead of golden and leak shapes
  test_docs() {
    local srun=0 src=0
    side_start suite tmp/land-docs.txt --only docs && srun=1
    if ! onhost suite tmp/land-scripts.txt --host "$host" --clone "$clone" --jobs "${LANDQ_JOBS:-6}" suite --only scripts; then
      grep -av "post-quantum\|^\*\*" tmp/land-scripts.txt | tail -7
      fail "SCRIPT TESTS FAILED"
    fi
    if [ $srun = 1 ]; then side_wait suite tmp/land-docs.txt; src=$?; else src=2; fi
    [ $src = 2 ] && { onhost suite tmp/land-docs.txt --host "$host" --clone "$clone" --jobs "${LANDQ_JOBS:-6}" suite --only docs; src=$?; }
    if [ $src != 0 ]; then
      grep -av "post-quantum\|^\*\*" tmp/land-docs.txt | tail -7
      fail "DOCS CHECK FAILED"
    fi
  }

  merge_dev() { merge_ref dev "Merge branch 'dev' into $(git symbolic-ref --short HEAD)" theirs; }
  local tsha=() i
  if [ $train = 1 ]; then
    # the train: every branch merged --no-ff onto dev in queue order, each with its own message; tested once
    for i in "${!tw[@]}"; do
      echo "train: merging worker/${tw[$i]}"
      merge_ref "worker/${tw[$i]}" "${tm[$i]}" ours
      tsha+=("$(git rev-parse HEAD)")
    done
  else
    merge_dev
  fi
  local scope; scope=$(scope_of)
  [ "${LANDQ_SCOPE:-auto}" = full ] && scope="full (LANDQ_SCOPE=full)"
  case "$scope" in
    (docs*) echo "scope: docs and scripts only (${scope#docs } paths under docs/, changelog.d/, site/, .github/, scripts/ or *.md; none under src/, runtime/, lib/, std/, bootstrap/, tests/): no golden, leak shapes or regen; docs check and script tests"
            test_docs ;;
    (*) echo "scope: full: ${scope#full }"
        test_full
        regen ;;
  esac
  if ! git merge-base --is-ancestor dev HEAD; then
    echo "dev moved; merging it again$([ "${scope%% *}" = full ] && echo " and regenerating")"
    merge_dev
    [ "${scope%% *}" = full ] && regen
  fi
  if [ -f scripts/ci/golden-commit-check.sh ]; then
    bash scripts/ci/golden-commit-check.sh dev..HEAD > tmp/land-gcc.txt 2>&1 || { tail -3 tmp/land-gcc.txt; fail "GOLDEN-COMMIT-CHECK FAILED"; }
  fi
  # The CI's static index checks (ci.yml "other parts"): under a second, and a changed signature fails them on dev otherwise.
  local chk
  for chk in api-index-check printer-boundary-check libc-inventory-check inventory-check; do
    [ -f scripts/ci/$chk.sh ] || continue
    bash scripts/ci/$chk.sh > tmp/land-$chk.txt 2>&1 \
      || { tail -3 tmp/land-$chk.txt; fail "$(echo "$chk" | tr a-z A-Z) FAILED"; }
  done
  cd "$main" || fail "NO MAIN CHECKOUT"
  if [ $train = 1 ]; then
    # dev is an ancestor of the train (checked above): dev moves to it, so each branch's --no-ff merge lands as made
    local mtry=1 mout
    until mout=$(GIT_ALLOW_PROTECTED=1 git -c rerere.enabled=false merge -q --ff-only land/train 2>&1); do
      echo "$mout"
      transient "$mout" && [ "$mtry" -le "${LANDQ_TX_TRIES:-3}" ] || fail "MERGE INTO DEV FAILED"
      echo "transient: merge into dev; retry $mtry/${LANDQ_TX_TRIES:-3} in ${LANDQ_TX_WAIT:-20}s"
      mtry=$((mtry + 1)); sleep "${LANDQ_TX_WAIT:-20}"
    done
    for i in "${!tw[@]}"; do echo "TRAIN-LANDED ${tw[$i]} ${tsha[$i]}"; done
    rm_train_wt
    _train_wt=""
    echo "LANDED $(git rev-parse dev)"
    return 0
  fi
  # a git process of an editor or a status call can hold .git/index.lock or a ref lock for a moment (entry 27, 2026-12-19):
  # wait and try again
  local mtry=1 mout
  until mout=$(GIT_ALLOW_PROTECTED=1 git -c rerere.enabled=false merge -q --no-ff "worker/$id" -m "$msg" 2>&1); do
    echo "$mout"
    git merge --abort 2> /dev/null
    transient "$mout" && [ "$mtry" -le "${LANDQ_TX_TRIES:-3}" ] || fail "MERGE INTO DEV FAILED"
    echo "transient: merge into dev; retry $mtry/${LANDQ_TX_TRIES:-3} in ${LANDQ_TX_WAIT:-20}s"
    mtry=$((mtry + 1)); sleep "${LANDQ_TX_WAIT:-20}"
    # git 2.39 (Debian 12) leaves MERGE_HEAD when the index could not be written, and the abort above ran while the
    # lock was still held: abort again now, or the retry and every later landing stop on "not concluded your merge"
    [ ! -e "$(git rev-parse --git-path MERGE_HEAD)" ] || git merge --abort 2> /dev/null
  done
  [ -z "$mout" ] || echo "$mout"
  echo "LANDED $(git rev-parse dev)"
}

land_branch "$@"; exit $?

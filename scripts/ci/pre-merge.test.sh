#!/usr/bin/env bash
# Tests scripts/ci/pre-merge.sh through a real `git merge` in a scratch repo under tmp/, its hooks directory holding a
# pre-merge-commit hook that calls it, as the global hook does. golden-commit-check.sh and bootstrap-fresh.sh are the real ones;
# freeze-check.sh and docs/check.sh are stubs that record their arguments and fail when the merged tree has a file `bad-<name>`.
# contract-diff-check.sh is the real one, its `bayan` a stub whose dump-contracts prints the file (lib/c.byn holds dump lines);
# it runs as dev has it, so a branch replacing it or pinned-bayan.sh is still refused, and a main without it skips it.
# A clean merge into dev commits; a branch with a source+golden commit, a stale bootstrap, a failing freeze or docs check is
# refused with the merge left in progress, in an octopus merge whichever head it is; a merge into another branch is not checked; a usage error exits 2.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/pre-merge-test"; rm -rf "$t"; mkdir -p "$t/repo/scripts/ci" "$t/repo/scripts/docs" "$t/hooks"; cd "$t/repo"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1  # git never reaches the checkout's .git or the machine's config (020 wp1 undeclared)
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0="$t/hooks"
printf '#!/bin/sh\nexec bash scripts/ci/pre-merge.sh "$(git symbolic-ref --short HEAD)"\n' > "$t/hooks/pre-merge-commit"
chmod +x "$t/hooks/pre-merge-commit"
git init -q -b dev .
printf 'tmp/\n' > .gitignore
cp "$root/scripts/ci/pre-merge.sh" "$root/scripts/ci/golden-commit-check.sh" "$root/scripts/ci/bootstrap-fresh.sh" "$root/scripts/ci/contract-diff-check.sh" scripts/ci/
cp "$root/scripts/pinned-bayan.sh" scripts/
printf '#!/bin/sh\n[ "$1" = help ] && exit 0\nshift\ncat "$@"\n' > "$t/bayan"; chmod +x "$t/bayan"
export CONTRACT_DIFF_BAYAN="$t/bayan"
stub() { printf '#!/usr/bin/env bash\necho "$*" >> "%s/%s.args"\n[ ! -e bad-%s ] || { echo "%s: FAIL stub"; exit 1; }\n' "$t" "$1" "$1" "$1" > "$2"; }
stub freeze scripts/ci/freeze-check.sh
stub docs scripts/docs/check.sh
mkdir -p tests/cases/lex src bootstrap lib
echo 0 > tests/cases/FREEZE.tsv; echo 0 > src/a.byn; echo 0 > bootstrap/bayan.c; printf 'f()\texpects\t(> a 0)\n' > lib/c.byn
git add -A; git commit -qm "chore: base"
base="$(git rev-parse HEAD)"

# branch <name> <commit-step>...: a branch off base, one commit per step "<message>|<path>[ <path>]"
branch() {
  local name="$1"; shift
  git checkout -q -b "$name" "$base"
  local step msg p
  for step in "$@"; do
    msg="${step%%|*}"
    for p in ${step#*|}; do mkdir -p "$(dirname "$p")"; echo "$name" >> "$p"; done
    git add -A; git commit -qm "$msg"
  done
  git checkout -q dev
}
# merge <branch>: rc of `git merge --no-ff`; err in $t/err
merge() { local rc=0; git merge -q --no-ff -m "merge: $1" "$1" > /dev/null 2> "$t/err" || rc=$?; return $rc; }
in_progress() { git rev-parse -q --verify MERGE_HEAD > /dev/null; }

branch good "feat: source|src/g.byn" "chore: bootstrap|bootstrap/g.c" "test: expected of T1|tests/cases/lex/g.tokens"
merge good || fail "a clean branch was refused: $(cat "$t/err")"
in_progress && fail "a clean merge left MERGE_HEAD"
grep -qx '' "$t/freeze.args" || fail "freeze-check did not run in worktree mode: $(cat "$t/freeze.args")"
[ -s "$t/docs.args" ] || fail "the docs check did not run"
grep -qx "freeze-check $(git rev-parse 'HEAD^{tree}') ok" .git/bayan-checks-passed || fail "the passed freeze-check was not recorded for the merged tree"
[ "$(grep -vc '^freeze-check [0-9a-f]* ok$' .git/bayan-checks-passed)" = 0 ] || fail "more than the freeze-check was recorded: $(cat .git/bayan-checks-passed)"

branch mixed "feat: source and golden|src/m.byn tests/cases/lex/m.tokens" "chore: bootstrap|bootstrap/m.c"
merge mixed && fail "a source+golden commit merged"
grep -q 'golden-commit-check' "$t/err" || fail "the refusal does not name golden-commit-check: $(cat "$t/err")"
grep -q 'merge --abort' "$t/err" || fail "the refusal does not say how to back out"
in_progress || fail "a refused merge is not left in progress"
git merge --abort

branch stale "feat: source only|src/s.byn"
merge stale && fail "a compiler change without a bootstrap regeneration merged"
grep -q 'bootstrap-fresh' "$t/err" || fail "the refusal does not name bootstrap-fresh"
git merge --abort
# an octopus merge: each head is checked, so a source+golden head and a stale-bootstrap head are both named
rc=0; git merge -q --no-ff -m "merge: octopus" mixed stale > /dev/null 2> "$t/err" || rc=$?
[ $rc != 0 ] || fail "an octopus merge of two refused heads merged"
grep -q 'golden-commit-check' "$t/err" && grep -q 'bootstrap-fresh' "$t/err" || fail "the octopus refusal does not name both heads' checks: $(cat "$t/err")"
git merge --abort

nrec="$(grep -c . .git/bayan-checks-passed)"
branch freeze "chore: marker|bad-freeze"
merge freeze && fail "a failing freeze-check merged"
grep -q 'freeze-check failed' "$t/err" || fail "the refusal does not name freeze-check: $(cat "$t/err")"
git merge --abort
[ "$(grep -c . .git/bayan-checks-passed)" = "$nrec" ] || fail "a failed freeze-check recorded a pass: $(cat .git/bayan-checks-passed)"

git checkout -q -b weaken "$base"; : > lib/c.byn; git commit -qam "feat: drop a contract"; git checkout -q dev
merge weaken && fail "a branch removing a contract merged"
grep -q 'contract-diff-check' "$t/err" && grep -q '^removed lib/c.byn f() expects' "$t/err" \
  || fail "the refusal does not name contract-diff-check and the removed contract: $(cat "$t/err")"
git merge --abort
# the gate and its pinned-bayan.sh run as dev has them: a branch cannot switch them off
git checkout -q -b gate-off "$base"; : > lib/c.byn; echo 'exit 0' > scripts/ci/contract-diff-check.sh
git commit -qam "feat: drop a contract, gate off"; git checkout -q dev
merge gate-off && fail "a branch that replaced the gate merged"
grep -q '^removed lib/c.byn f() expects' "$t/err" || fail "gate-off: the refusal does not name the removed contract: $(cat "$t/err")"
git merge --abort
printf '#!/bin/sh\nexit 0\n' > "$t/null-bayan"; chmod +x "$t/null-bayan"
git checkout -q -b pin-swap "$base"; : > lib/c.byn; printf '#!/bin/sh\necho %s/null-bayan\n' "$t" > scripts/pinned-bayan.sh
git commit -qam "feat: drop a contract, own dumper"; git checkout -q dev
rc=0; CONTRACT_DIFF_BAYAN= PINNED_BAYAN="$t/bayan" git merge -q --no-ff -m "merge: pin-swap" pin-swap > /dev/null 2> "$t/err" || rc=$?
[ $rc != 0 ] || fail "a branch that replaced pinned-bayan.sh merged"
grep -q '^removed lib/c.byn f() expects' "$t/err" || fail "pin-swap: the refusal does not name the removed contract: $(cat "$t/err")"
git merge --abort

branch docs "docs: marker|bad-docs"
merge docs && fail "a failing docs check merged"
grep -q 'docs-check' "$t/err" || fail "the refusal does not name the docs check"
git merge --abort

# every gate script runs as dev (HEAD) has it: a branch cannot switch off golden-commit-check, bootstrap-fresh,
# freeze-check (nor bypass it by deleting FREEZE.tsv), or docs/check.sh
git checkout -q -b golden-off "$base"
mkdir -p tests/cases/lex
echo x >> src/m.byn; echo x >> tests/cases/lex/m.tokens; echo 'exit 0' > scripts/ci/golden-commit-check.sh
git add -A; git commit -qm "feat: source and golden, gate off"
echo x >> bootstrap/m.c; git add -A; git commit -qm "chore: bootstrap"
git checkout -q dev
merge golden-off && fail "a branch that replaced golden-commit-check.sh merged"
grep -q 'golden-commit-check' "$t/err" || fail "golden-off: refusal does not name golden-commit-check: $(cat "$t/err")"
git merge --abort

git checkout -q -b bootstrap-off "$base"
echo x >> src/s.byn; echo 'exit 0' > scripts/ci/bootstrap-fresh.sh
git add -A; git commit -qm "feat: source only, gate off"
git checkout -q dev
merge bootstrap-off && fail "a branch that replaced bootstrap-fresh.sh merged"
grep -q 'bootstrap-fresh' "$t/err" || fail "bootstrap-off: refusal does not name bootstrap-fresh: $(cat "$t/err")"
git merge --abort

git checkout -q -b freeze-off "$base"
echo x > bad-freeze; echo 'exit 0' > scripts/ci/freeze-check.sh
git add -A; git commit -qm "chore: bad freeze, gate off"
git checkout -q dev
merge freeze-off && fail "a branch that replaced freeze-check.sh merged"
grep -q 'freeze-check failed' "$t/err" || fail "freeze-off: refusal does not name freeze-check: $(cat "$t/err")"
git merge --abort

git checkout -q -b freeze-rm "$base"
git rm -q tests/cases/FREEZE.tsv; echo x > bad-freeze
git add -A; git commit -qm "chore: drop FREEZE.tsv"
git checkout -q dev
merge freeze-rm && fail "a branch that removed FREEZE.tsv skipped freeze-check"
grep -q 'freeze-check failed' "$t/err" || fail "freeze-rm: refusal does not name freeze-check: $(cat "$t/err")"
git merge --abort

git checkout -q -b docs-off "$base"
echo x > bad-docs; echo 'exit 0' > scripts/docs/check.sh
git add -A; git commit -qm "docs: bad docs, gate off"
git checkout -q dev
merge docs-off && fail "a branch that replaced scripts/docs/check.sh merged"
grep -q 'docs-check' "$t/err" || fail "docs-off: refusal does not name docs-check: $(cat "$t/err")"
git merge --abort

# BAYAN_DOCS_ROOT-aware docs/check.sh runs HEAD's check.sh and helper scripts (e.g. version.sh) against the merged tree
git checkout -q -b docs-root-base "$base"
mkdir -p scripts/release
printf 'check_root() { [ ! -e "$1/bad-docs" ] || { echo "docs-helper: FAIL"; exit 1; }; }\n' > scripts/release/version.sh
printf '#!/usr/bin/env bash\nhere="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"\nroot="${BAYAN_DOCS_ROOT:-$here}"\n. "$here/scripts/release/version.sh"\ncheck_root "$root"\n' > scripts/docs/check.sh
git add -A; git commit -qm "chore: BAYAN_DOCS_ROOT docs gate"
git checkout -q -b docs-helper-off docs-root-base
echo x > bad-docs; printf 'check_root() { return 0; }\n' > scripts/release/version.sh
git add -A; git commit -qm "docs: bad docs, helper off"
git checkout -q dev
dev_saved="$(git rev-parse HEAD)"
git reset -q --hard docs-root-base
merge docs-helper-off && fail "a branch that replaced scripts/release/version.sh merged"
grep -q 'docs-helper: FAIL' "$t/err" || fail "docs-helper-off: refusal did not run HEAD's version.sh: $(cat "$t/err")"
git merge --abort
git reset -q --hard "$dev_saved"

# a main from before the gate (no contract-diff-check.sh): the check is skipped
git checkout -q -b main "$base"; git rm -q scripts/ci/contract-diff-check.sh; git commit -qm "chore: no gate"
merge weaken || fail "a merge into a main without the gate was refused: $(cat "$t/err")"
grep -qx 'contract-diff-check: skipped, main has no scripts/ci/contract-diff-check.sh' "$t/err" || fail "no skip line: $(cat "$t/err")"
git checkout -q dev

git checkout -q -b other "$base"
merge mixed || fail "a merge into a task branch was checked: $(cat "$t/err")"
git checkout -q dev

# the silent-revert guard: dev moves on, the branch (made off the old base) is `reset --soft` onto dev, its tree still holding
# the old file, so it reverts dev's change; a normal branch off the old base passes; BAYAN_ALLOW_REVERT=1 overrides
echo v1 > doc-r.txt; git add -A; git commit -qm "chore: r v1"; rbase="$(git rev-parse HEAD)"
git checkout -q -b o00y; echo mine > doc-own.txt; git add -A; git commit -qm "feat: own"; git checkout -q dev
echo v2 > doc-r.txt; git commit -qam "chore: r v2"
git checkout -q o00y; git reset -q --soft dev; git commit -qm "feat: own, rebuilt"; git checkout -q dev
merge o00y && fail "a branch reverting dev's change merged"
grep -q 'silent-revert-guard' "$t/err" && grep -q 'doc-r.txt' "$t/err" && grep -q 'git checkout' "$t/err" || fail "the revert refusal lacks files or fix: $(cat "$t/err")"
git merge --abort
rc=0; BAYAN_ALLOW_REVERT=1 git merge -q --no-ff -m "merge: o00y" o00y > /dev/null 2> "$t/err" || rc=$?
[ $rc = 0 ] || fail "BAYAN_ALLOW_REVERT=1 did not allow it: $(cat "$t/err")"
git reset -q --hard HEAD^
git checkout -q -b normal "$rbase"; echo n > doc-n.txt; git add -A; git commit -qm "feat: n"; git checkout -q dev
merge normal || fail "a normal branch off an older base was refused: $(cat "$t/err")"

rc=0; bash scripts/ci/pre-merge.sh > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "no argument exited $rc"
rc=0; bash scripts/ci/pre-merge.sh dev > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "dev with no merge in progress exited $rc"
rm -rf "$t"
echo "pre-merge.test: ok"

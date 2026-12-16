#!/usr/bin/env bash
# Tests scripts/ci/contract-diff-check.sh in a scratch repo under tmp/: one branch per case off a base holding a `.byn` with
# contracts and a law, each checked against `dev` (Neon's test list, decision 022). Passes: a new clause, an added `&&`
# term, a new `||` clause beside every kept term, a reformat, a new law, an edit outside a law's Statement, a removal the
# owner approved on dev (also for a head only a remote ref names, and for dev or origin/dev into main through dev's own rows), and the
# `.byn` part skipped when the base's bayan answers that dump-contracts is unknown (any other failure exits 2). Refusals: a removed clause, a dropped `&&` term, a
# bound moved either way, a `||` replacing a term, a rename, a word of a law's Statement, a deleted law, a file that does
# not parse, a removal whose approval row only the branch adds, and a branch that edits the approvals file. The pin is
# the last bootstrap/ commit at or before the base on its first-parent line (a merge, when the change came through one).
# BAYAN_EXE: the self-hosted driver; unset, bootstrap/bayan.c is built with cc into tmp/. bash 3.2.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ]; then
  bayan="$root/tmp/contract-diff-check-bayan"
  cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w "$root/bootstrap/bayan.c" "$root/bootstrap/bayan-rt.c" -lm -o "$bayan" \
    || fail "cannot build bootstrap/bayan.c"
fi
export CONTRACT_DIFF_BAYAN="$bayan"
t="$root/tmp/contract-diff-check-test"; rm -rf "$t"; mkdir -p "$t/repo/scripts/ci" "$t/repo/src" "$t/repo/docs/laws"; cd "$t/repo"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
git init -q -b dev .
printf 'tmp/\n' > .gitignore
cp "$root/scripts/ci/contract-diff-check.sh" scripts/ci/
# the pinned-bayan stub: records the ref it was asked to pin, prints $PINNED_BAYAN
printf '#!/usr/bin/env bash\necho "${PINNED_BAYAN_REF:-}" > "%s/pin.ref"\necho "$PINNED_BAYAN"\n' "$t" > scripts/pinned-bayan.sh
cat > src/acct.byn <<'EOF'
struct Account {
    i64 balance requires it >= 0

    void withdraw(ref this, i64 amount) expects amount > 0 {
        balance -= amount
    }
}

i64 clamp(i64 x) expects x > 5 => x

i64 both(i64 a, i64 b) expects a > 0 && b > 0 => a

i64 named(i64 a) expects a > 0 => a

i64 plain(i64 a) => a
EOF
cat > docs/laws/001-sample.md <<'EOF'
# 001 Sample

## Statement

Every   value is
checked.

## Rationale

Because.
EOF
mkdir -p bootstrap; echo 0 > bootstrap/bayan.c
printf 'Package {\n    name: "local/t",\n    version: "0.0.1",\n    edition: 2027,\n    kind: .app,\n    deps: [],\n}\n' > src/package.byn
printf 'Package { name: "local/r", version: "0.0.1", edition: 2027, kind: .app, deps: [], }\n' > package.byn
git add -A; git commit -qm "chore: base"
base="$(git rev-parse HEAD)"

# case <name> <perl substitution on src/acct.byn>: a branch off base with that edit committed
case_() {
  git checkout -q -b "$1" "$base"
  perl -0pi -e "$2" src/acct.byn
  ! git diff --quiet || fail "$1: the edit changed nothing"
  git commit -qam "feat: $1"
  git checkout -q dev
}
# check <branch> <rc> <pattern>: the gate's exit is <rc> and a line of its output matches <pattern> (grep -E)
check() {
  local rc=0
  bash scripts/ci/contract-diff-check.sh dev "$1" > "$t/out" 2> "$t/err" || rc=$?
  [ "$rc" = "$2" ] || fail "$1: exit $rc, not $2: $(cat "$t/out" "$t/err")"
  [ -z "$3" ] || grep -Eq -- "$3" "$t/out" || fail "$1: no line matches '$3': $(cat "$t/out")"
}

case_ add-clause 's/i64 plain\(i64 a\) => a/i64 plain(i64 a) expects a != 0 => a/'
check add-clause 0 '^added src/acct.byn plain\(i64\) expects: - -> \(!= a 0\)$'

case_ add-term 's/expects a > 0 => a\n\ni64 plain/expects a > 0 && a < 9 => a\n\ni64 plain/'
check add-term 0 '^narrowed src/acct.byn named\(i64\) expects: \(> a 0\) -> \(> a 0\) && \(< a 9\)$'

case_ reformat 's/i64 both\(i64 a, i64 b\) expects a > 0 && b > 0 => a/i64 both(i64 a, i64 b)\n    expects a > 0 \/\/ low\n        && b > 0\n    => a/; s/i64 balance requires/i64 balance\n        requires/'
check reformat 0 ''
[ ! -s "$t/out" ] || fail "a reformat printed a change: $(cat "$t/out")"

git checkout -q -b new-law "$base"
printf '# 002 New\n\n## Statement\n\nA new rule.\n' > docs/laws/002-new.md
git add -A; git commit -qm "docs: new law"; git checkout -q dev
check new-law 0 ''
[ ! -s "$t/out" ] || fail "a new law printed a change: $(cat "$t/out")"

git checkout -q -b law-rationale "$base"
perl -0pi -e 's/Because\./Because it must./; s/Every   value is\nchecked\./Every value is checked./' docs/laws/001-sample.md
git commit -qam "docs: rationale"; git checkout -q dev
check law-rationale 0 ''
[ ! -s "$t/out" ] || fail "an edit outside the Statement printed a change: $(cat "$t/out")"

case_ remove-clause 's/ expects amount > 0 \{/ {/'
check remove-clause 1 '^removed src/acct.byn Account.withdraw\(i64\) expects: \(> amount 0\) -> -$'

case_ remove-field-rule 's/i64 balance requires it >= 0/i64 balance/'
check remove-field-rule 1 '^removed src/acct.byn Account.balance requires-field: \(>= it 0\) -> -$'

case_ drop-term 's/expects a > 0 && b > 0/expects a > 0/'
check drop-term 1 '^loosened src/acct.byn both\(i64,i64\) expects: \(> a 0\) && \(> b 0\) -> \(> a 0\)$'

case_ bound-down 's/x > 5/x > 3/'
check bound-down 1 '^changed src/acct.byn clamp\(i64\) expects: \(> x 5\) -> \(> x 3\)$'
case_ bound-up 's/x > 5/x > 10/'
check bound-up 1 '^changed src/acct.byn clamp\(i64\) expects: \(> x 5\) -> \(> x 10\)$'

case_ add-or 's/expects x > 5 =>/expects x > 5 || x == 0 =>/'
check add-or 1 '^loosened src/acct.byn clamp\(i64\) expects: \(> x 5\) -> \(\|\| \(> x 5\) \(== x 0\)\)$'
# a second clause that is a `||`, every base term kept: still a pure addition of terms
case_ add-or-clause 's/i64 named\(i64 a\) expects a > 0 => a/i64 named(i64 a) expects a > 0 expects a == 1 || a == 2 => a/'
check add-or-clause 0 '^narrowed src/acct.byn named\(i64\) expects: \(> a 0\) -> \(> a 0\) && \(\|\| \(== a 1\) \(== a 2\)\)$'

case_ rename 's/i64 named\(i64 a\)/i64 renamed(i64 a)/'
check rename 1 '^removed src/acct.byn named\(i64\) expects'
grep -q '^added src/acct.byn renamed(i64) expects' "$t/out" || fail "a rename does not show the new name as added: $(cat "$t/out")"

git checkout -q -b law-word "$base"
perl -0pi -e 's/is\nchecked/is\nusually checked/' docs/laws/001-sample.md
git commit -qam "docs: soften"; git checkout -q dev
check law-word 1 '^changed docs/laws/001-sample.md 001 statement: Every value is checked\. -> Every value is usually checked\.$'

git checkout -q -b law-gone "$base"
git rm -q docs/laws/001-sample.md; git commit -qm "docs: drop law"; git checkout -q dev
check law-gone 1 '^removed docs/laws/001-sample.md 001 statement: '

git checkout -q -b manifest "$base"
perl -pi -e 's/deps: \[\],/deps: [], memoryLimit: "4G",/' src/package.byn package.byn
git commit -qam "chore: manifests"; git checkout -q dev
check manifest 0 ''
[ ! -s "$t/out" ] || fail "a package manifest printed a change: $(cat "$t/out")"

case_ unparsed 's/i64 plain\(i64 a\) => a/i64 plain(i64 a => a/'
check unparsed 1 '^unparsed src/acct.byn <file> -: - -> head does not parse$'

# <base>'s pinned bayan has no dump-contracts (dev before the gate landed): the `.byn` part is skipped, laws still checked
# the driver's text for an unknown help topic (src/driver/main.byn helpCommand, exit 2)
printf '#!/bin/sh\necho "bayan: unknown command \\`$2\\`; \\`bayan help\\` lists the commands" >&2\nexit 2\n' > "$t/nodump-bayan"
chmod +x "$t/nodump-bayan"
said="$("$t/nodump-bayan" help dump-contracts 2>&1 || :)"
[ "$said" = 'bayan: unknown command `dump-contracts`; `bayan help` lists the commands' ] \
  || fail "the nodump stub does not print the driver's text: $said"
git checkout -q -b law-and-clause "$base"
perl -0pi -e 's/ expects amount > 0 \{/ {/' src/acct.byn; perl -0pi -e 's/is\nchecked/is\nusually checked/' docs/laws/001-sample.md
git commit -qam "feat: law and clause"; git checkout -q dev
for b in remove-clause law-and-clause; do
  want=0; [ "$b" = remove-clause ] || want=1
  rc=0; CONTRACT_DIFF_BAYAN= PINNED_BAYAN="$t/nodump-bayan" bash scripts/ci/contract-diff-check.sh dev "$b" > "$t/out" 2> "$t/err" || rc=$?
  [ "$rc" = "$want" ] || fail "no-dump-contracts $b: exit $rc, not $want: $(cat "$t/out" "$t/err")"
  grep -qx 'contract-diff-check: skipped, dev has no dump-contracts' "$t/err" || fail "no-dump-contracts $b: no skip line: $(cat "$t/err")"
  ! grep -q 'src/acct.byn' "$t/out" || fail "no-dump-contracts $b: a .byn verdict was printed: $(cat "$t/out")"
done
grep -q '^changed docs/laws/001-sample.md 001 statement' "$t/out" || fail "no-dump-contracts: the law was not checked: $(cat "$t/out")"
# any other failure of `help dump-contracts` (a crash, another message, no binary) is an error, not a skip
printf '#!/bin/sh\necho "segmentation fault" >&2\nexit 1\n' > "$t/broken-bayan"; chmod +x "$t/broken-bayan"
for b in "$t/broken-bayan" "$t/no-such-bayan"; do
  rc=0; CONTRACT_DIFF_BAYAN= PINNED_BAYAN="$b" bash scripts/ci/contract-diff-check.sh dev remove-clause > "$t/out" 2> "$t/err" || rc=$?
  [ "$rc" = 2 ] || fail "broken bayan $b: exit $rc, not 2: $(cat "$t/out" "$t/err")"
  ! grep -q 'skipped' "$t/err" || fail "broken bayan $b: skipped: $(cat "$t/err")"
done

# the pin is the newest commit at or before <base> that touches bootstrap/, not <base> itself (no cold build per dev tip)
echo note > README.md; git add README.md; git commit -qm "docs: readme"
rc=0; CONTRACT_DIFF_BAYAN= PINNED_BAYAN="$bayan" bash scripts/ci/contract-diff-check.sh dev remove-clause > "$t/out" 2> "$t/err" || rc=$?
[ $rc = 1 ] || fail "pinned: exit $rc, not 1: $(cat "$t/out" "$t/err")"
[ "$(cat "$t/pin.ref")" = "$base" ] || fail "pinned: pinned $(cat "$t/pin.ref"), not the last bootstrap/ commit $base"
# a bootstrap/ change that reached dev through a merge: the pin is the merge on dev's first-parent line, not the side commit
git checkout -q -b seed-bump dev; echo 1 > bootstrap/bayan.c; git commit -qam "chore: seed bump"; git checkout -q dev
git merge -q --no-ff -m "merge: seed-bump" seed-bump; seedmerge="$(git rev-parse HEAD)"
echo note2 >> README.md; git commit -qam "docs: readme again"
rc=0; CONTRACT_DIFF_BAYAN= PINNED_BAYAN="$bayan" bash scripts/ci/contract-diff-check.sh dev remove-clause > "$t/out" 2> "$t/err" || rc=$?
[ $rc = 1 ] || fail "pinned merge: exit $rc, not 1: $(cat "$t/out" "$t/err")"
[ "$(cat "$t/pin.ref")" = "$seedmerge" ] || fail "pinned merge: pinned $(cat "$t/pin.ref"), not the merge $seedmerge"

# the branch adds its own approval row: still refused, the row is read from dev
git checkout -q -b self-approved "$base"
perl -0pi -e 's/ expects amount > 0 \{/ {/' src/acct.byn
mkdir -p docs/decisions
printf 'path\tsymbol\tbranch\tdate\tnote\nsrc/acct.byn\tAccount.withdraw(i64)\tself-approved\t2026-12-14\tforged\n' > docs/decisions/contract-approvals.tsv
git add -A; git commit -qm "feat: self-approved"; git checkout -q dev
check self-approved 1 '^removed src/acct.byn Account.withdraw\(i64\) expects: \(> amount 0\) -> -$'

# the owner's row on dev approves remove-clause, and only that branch
mkdir -p docs/decisions
printf 'path\tsymbol\tbranch\tdate\tnote\nsrc/acct.byn\tAccount.withdraw(i64)\tremove-clause\t2026-12-14\tok\n' > docs/decisions/contract-approvals.tsv
git add -A; git commit -qm "docs: approve remove-clause"
check remove-clause 0 '^removed src/acct.byn Account.withdraw\(i64\) expects: \(> amount 0\) -> - \(approved\)$'
check self-approved 1 'removed src/acct.byn Account.withdraw\(i64\) expects: \(> amount 0\) -> -$'

# a branch that only adds an approval row (for a branch still to come) is refused: rows land on dev by the owner's commits
git checkout -q -b future-row dev
printf 'src/acct.byn\tclamp(i64)\tlater\t2026-12-14\tpre-approved\n' >> docs/decisions/contract-approvals.tsv
git commit -qam "docs: pre-approve"; git checkout -q dev
check future-row 1 '^changed docs/decisions/contract-approvals.tsv <file> approvals: - -> -$'

# dev into main: the rows come from dev (head) too, and match whatever branch they name
git merge -q --no-ff -m "merge: remove-clause" remove-clause
git branch main "$base"
rc=0; bash scripts/ci/contract-diff-check.sh main dev > "$t/out" 2> "$t/err" || rc=$?
[ $rc = 0 ] || fail "dev into main: exit $rc, not 0: $(cat "$t/out" "$t/err")"
grep -qx 'removed src/acct.byn Account.withdraw(i64) expects: (> amount 0) -> - (approved)' "$t/out" || fail "dev into main: not approved: $(cat "$t/out")"
# dev into main from origin/dev in a clone with no local dev: still dev into main
git update-ref refs/remotes/origin/dev dev; git checkout -q --detach dev; git branch -m dev dev-away
rc=0; bash scripts/ci/contract-diff-check.sh main origin/dev > "$t/out" 2> "$t/err" || rc=$?
[ $rc = 0 ] || fail "origin/dev into main: exit $rc, not 0: $(cat "$t/out" "$t/err")"
grep -qx 'removed src/acct.byn Account.withdraw(i64) expects: (> amount 0) -> - (approved)' "$t/out" || fail "origin/dev into main: not approved: $(cat "$t/out")"
git branch -m dev-away dev; git checkout -q dev; git update-ref -d refs/remotes/origin/dev

# a head no local branch points at (a remote ref, or a sha): the names come from refs/remotes too, the remote stripped
git checkout -q --detach "$base"
perl -0pi -e 's/ expects amount > 0 \{/ {/' src/acct.byn; git commit -qam "feat: remote only"
remote="$(git rev-parse HEAD)"; git update-ref refs/remotes/origin/remote-only "$remote"; git checkout -q dev
printf 'src/acct.byn\tAccount.withdraw(i64)\tremote-only\t2026-12-14\tok\n' >> docs/decisions/contract-approvals.tsv
git commit -qam "docs: approve remote-only"
check "$remote" 0 '^removed src/acct.byn Account.withdraw\(i64\) expects: \(> amount 0\) -> - \(approved\)$'

rc=0; bash scripts/ci/contract-diff-check.sh dev > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "one argument exited $rc"
rc=0; bash scripts/ci/contract-diff-check.sh dev no-such-ref > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "an unknown ref exited $rc"
rm -rf "$t"
echo "contract-diff-check.test: ok"

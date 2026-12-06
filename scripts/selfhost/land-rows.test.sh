#!/bin/bash
# land.sh --check-scope for each row of specs.tsv (010 by its old two-argument form, 011 by name) on a throwaway repo under tmp/,
# with the real wave-brief (run from this checkout by land.sh), guard.sh and specs.tsv: a branch that touches the row's own .byn file and its shared-state files is
# accepted, one that touches the other row's shared-state file is refused with the guard's scope message; an unknown spec is refused;
# the brief lands in the row's tmp dir. It fails if specs.tsv loses the 011 or 012 row.
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
set -e
root="$(cd "$(dirname "$0")/../.." && pwd)"
r="$root/tmp/land-rows-test"
rm -rf "$r" && mkdir -p "$r/scripts/selfhost" && cd "$r"
awk -F'\t' '$1 == "010"' "$root/scripts/selfhost/specs.tsv" | grep -q . || { echo "FAIL: specs.tsv has no 010 row"; exit 1; }
awk -F'\t' '$1 == "011"' "$root/scripts/selfhost/specs.tsv" | grep -q . || { echo "FAIL: specs.tsv has no 011 row"; exit 1; }
awk -F'\t' '$1 == "012" && $7 == "src/driver" && $9 == "feat/012-self-hosted-bootstrap"' "$root/scripts/selfhost/specs.tsv" | grep -q . || { echo "FAIL: specs.tsv has no 012 row"; exit 1; }
awk -F'\t' '$1 == "017" && $7 == "src/driver" && $8 == "SelfhostDefaultT" && $9 == "feat/017-selfhost-default"' "$root/scripts/selfhost/specs.tsv" | grep -q . || { echo "FAIL: specs.tsv has no 017 row"; exit 1; }
awk -F'\t' '$1 == "018" && $7 == "src/semantics" && $8 == "SelfhostRevisionT" && $9 == "feat/018-rev-0021-checker"' "$root/scripts/selfhost/specs.tsv" | grep -q . || { echo "FAIL: specs.tsv has no 018 row"; exit 1; }
for f in specs.tsv guard.sh writer-protocol.md bayan-cheatsheet.md; do cp "$root/scripts/selfhost/$f" scripts/selfhost/; done
git init -q -b base
printf 'tmp/\n' > .gitignore
for d in 010-self-hosted-semantics 011-self-hosted-emitter; do
  mkdir -p docs/specs/$d; n=${d%%-*}
  printf -- '- [ ] T99 fixture — files: `a.byn` — covers: R1\n' > docs/specs/$d/$n-tasks.md; : > docs/specs/$d/$n-plan.md
done
printf '# Handoff\n' > docs/bayan-questions.md
git add -A && git commit -qm "test: base"
branch() { git switch -q -c "$1" base; for f in "${@:2}"; do mkdir -p "$(dirname "$f")"; echo "$1" > "$f"; done; git add -A; git commit -qm "test: $1"; git switch -q base; }
branch in010 src/semantics/a.byn src/semantics/ctx.byn
branch out010 src/semantics/a.byn src/emitter/lctx.byn
branch in011 src/emitter/a.byn src/emitter/lctx.byn src/emitter/cprint/cctx.byn
branch out011 src/emitter/a.byn src/semantics/ctx.byn
branch own011 src/emitter/a.byn src/emitter/other.byn
scope() { /bin/bash "$root/scripts/selfhost/land.sh" --check-scope "$@" 2>&1 || true; }
in010=$(scope T99 in010); out010=$(scope T99 out010)
in011=$(scope 011 T99 in011); out011=$(scope 011 T99 out011); own011=$(scope 011 T99 own011)
nospec=$(scope 099 T99 in011)
prompt011=$(grep -c -- "--spec 011" tmp/011-t99/prompt.md || true); prompt010=$(grep -c -- "--spec" tmp/010-t99/prompt.md || true)
cd "$root"; rm -rf "$r"
fail() { echo "FAIL: $1"; echo "$2"; exit 1; }
grep -q '^SCOPE OK T99$' <<<"$in010" || fail "010: an in-area branch was refused" "$in010"
grep -q 'scope: src/emitter/lctx.byn is outside --allow' <<<"$out010" && grep -q '^LAND REFUSED' <<<"$out010" || fail "010: a branch touching the 011 shared file was not refused" "$out010"
grep -q '^SCOPE OK T99$' <<<"$in011" || fail "011: an in-area branch (both shared-state files) was refused" "$in011"
grep -q 'scope: src/semantics/ctx.byn is outside --allow' <<<"$out011" && grep -q '^LAND REFUSED' <<<"$out011" || fail "011: a branch touching the 010 shared file was not refused" "$out011"
grep -q 'scope: src/emitter/other.byn is outside --allow' <<<"$own011" || fail "011: a .byn outside the task's --allow was accepted" "$own011"
grep -q '^LAND REFUSED: no row for spec 099' <<<"$nospec" || fail "an unknown spec was not refused" "$nospec"
[ "$prompt011" = 1 ] || fail "the 011 brief has no '--spec 011' guard line in tmp/011-t99" "$prompt011"
[ "$prompt010" = 0 ] || fail "the 010 brief carries --spec (its prompt must stay as it was)" "$prompt010"
echo PASS

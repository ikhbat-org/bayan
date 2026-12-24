#!/usr/bin/env bash
# Tests scripts/docs/renumber-codes.sh on a small repository under tmp/: the codes of text and names, two codes that swap,
# a retired and an unknown code, a range left by hand, skipped paths, an input blob and its trees renamed by their new
# hashes, a misnamed blob that keeps its name, the proof, which must fail when more than a code changed, and --undo, which gives the tree back.
#   bash scripts/docs/renumber-codes.test.sh
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
if command -v sha256sum > /dev/null 2>&1; then h() { sha256sum "$1" | cut -c1-64; }; else h() { shasum -a 256 "$1" | cut -c1-64; }; fi
fail() { echo "FAIL $1"; exit 1; }
run() { bash "$repo/scripts/docs/renumber-codes.sh" --root "$t" "$@"; }
t="$repo/tmp/renumber-codes-test"; rm -rf "$t"; mkdir -p "$t"; cd "$t"; git init -q -b feat/fixture .
s=docs/specs/038-diagnostic-codes; i=tests/cases/inputs
mkdir -p "$s" src/semantics docs/diagnostics "$i/files" "$i/trees" tests/cases/a history
printf 'tmp/\n' > .gitignore
printf 'old\tnew\tname\n2202\t2300\tTypeMismatch\n1001\t1002\tOne\n1002\t1001\tTwo\n5004\tretired\tGone\n' > "$s/038-map.tsv"
printf '# history\nhistory/\n%s/\n' "$s" > "$s/038-skip.txt"
printf 'a => "BYN2202"\n' > src/semantics/codes.byn
printf 'one\n' > docs/diagnostics/BYN1001.md; printf 'two\n' > docs/diagnostics/BYN1002.md
printf 'BYN1001 BYN1002, byn2202 BYN5004 BYN9999\nall of BYN1xxx\n' > docs/text.md
printf 'BYN1001\n' > history/old.md
printf 'BYN1001\n' > "بيت.byn"
printf 'BYN1002 in a blob\n' > b; blob="$(h b)"; mv b "$i/files/$blob"
printf 'x.byn\tfile:%s\n' "$blob" > b; tree="$(h b)"; mv b "$i/trees/$tree.tsv"
printf 'sub\ttree:%s\n' "$tree" > b; outer="$(h b)"; mv b "$i/trees/$outer.tsv"
lost=$(printf '%064d' 7); printf 'BYN1001 misnamed\n' > "$i/files/$lost"
printf 'tree:%s file:%s\n' "$outer" "$lost" > tests/cases/a/in
git add -A; git commit -qm 'test: base'
mkdir -p tmp; if run --undo > /dev/null 2>&1; then fail "--undo before --write"; fi

out="$(run)"
[ -z "$(git status --porcelain)" ] || fail "the dry run wrote: $(git status --porcelain)"
grep -q '^no row: BYN9999 (1)$' <<<"$out" || fail "unknown code not named: $out"
grep -q '^1 ranges and patterns left by hand' <<<"$out" || fail "the pattern was not counted: $out"

run --write > tmp/out || fail "--write: $(cat tmp/out)"
[ "$(head -n 1 docs/text.md)" = 'BYN1002 BYN1001, byn2300 BYN5004 BYN9999' ] || fail "text: $(cat docs/text.md)"
[ "$(cat docs/diagnostics/BYN1002.md)$(cat docs/diagnostics/BYN1001.md)" = onetwo ] || fail "the two names did not swap"
[ "$(cat history/old.md)" = BYN1001 ] || fail "a skipped path changed"
[ "$(cat بيت.byn)" = BYN1002 ] || fail "a path that is not ASCII was left out"
[ "$(cat "$i/files/$lost")" = 'BYN1002 misnamed' ] || fail "the misnamed blob"
ref="$(sed 's/^tree:\([0-9a-f]*\) .*/\1/' tests/cases/a/in)"
[ "$ref" != "$outer" ] && [ "$(h "$i/trees/$ref.tsv")" = "$ref" ] || fail "the outer tree: $ref"
sub="$(sed 's/.*tree://' "$i/trees/$ref.tsv")"; [ "$(h "$i/trees/$sub.tsv")" = "$sub" ] || fail "the inner tree: $sub"
leaf="$(sed 's/.*file://' "$i/trees/$sub.tsv")"; [ "$(cat "$i/files/$leaf")" = 'BYN1001 in a blob' ] || fail "the blob: $leaf"
[ "$(h "$i/files/$leaf")" = "$leaf" ] || fail "the blob's name: $leaf"

run --prove HEAD > tmp/out || fail "--prove: $(cat tmp/out)"
echo changed >> docs/text.md
if run --prove HEAD > tmp/out; then fail "the proof missed a changed line"; fi
grep -qx docs/text.md tmp/out || fail "the proof does not name the file: $(cat tmp/out)"
if run --write > tmp/out 2>&1; then fail "applied twice"; fi
[ "$(printf 'x BYN2202\n' | run --map-text)" = 'x BYN2300' ] || fail "--map-text"
# --undo gives a committed tree back, names and all; a retired number stays.
git checkout -q -- . ; git clean -fdq; run --write > /dev/null; git add -A; git commit -qm 'test: renumbered'
run --undo > /dev/null || fail "--undo"
git add -A; git diff --cached --quiet HEAD~1 || fail "--undo left: $(git diff --cached --name-status HEAD~1)"
echo "renumber-codes.test: ok"

#!/usr/bin/env bash
# Tests scripts/agents/alloc-id.sh in a scratch repo: max over dev and other branches, reservations, ranges, concurrency.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
cd "$t"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
a="$root/scripts/agents/alloc-id.sh"
git init -q -b dev .
mkdir -p docs runtime/tests src/semantics
printf '### Q5\n\n5. **x**\n' > docs/bayan-questions.md
printf '#define BYN_RUNTIME_VERSION 3\n' > runtime/bayan-rt.h
printf '    {3, 15u}, /* x */\n' > runtime/tests/runtime-version.c
printf 'plan BYN2010 A\n' > docs/diagnostics-allocated.txt
printf '// BYN2011\n' > src/semantics/codes.byn
git add -A; git commit -qm base
git checkout -q -b worker/x
printf '### Q9\n9. **y**\n' >> docs/bayan-questions.md
printf '#define BYN_RUNTIME_VERSION 4\n' > runtime/bayan-rt.h
printf '// BYN2015\n' >> src/semantics/codes.byn
git commit -qam branch; git checkout -q dev
[ "$(bash "$a" q --for t1)" = 10 ] || fail "q does not see the branch's Q9"
[ "$(bash "$a" q --for t2)" = 11 ] || fail "q reserved id was reissued"
[ "$(bash "$a" rt --for t3)" = 5 ] || fail "rt does not see the branch's version 4"
[ "$(bash "$a" diag --range 2000-3999 --for t4)" = 2016 ] || fail "diag does not see the branch's BYN2015"
[ "$(bash "$a" diag --range 5000-5999 --for t5)" = 5000 ] || fail "an empty range does not start at its low end"
grep -q '^q 10 t1 ' .git/bayan-id-reservations || fail "no reservation line"
git status --short | grep -q . && fail "the reservation file is tracked or visible"
out="$(for i in 1 2 3 4 5 6; do bash "$a" q --for p$i & done; wait)"
[ "$(printf '%s\n' "$out" | sort -u | wc -l | tr -d ' ')" = 6 ] || fail "concurrent calls returned duplicates: $out"
rc=0; bash "$a" bogus --for x > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "bad kind exited $rc"
rc=0; bash "$a" diag --for x > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "diag without a range exited $rc"
# --group (spec 038 R6)
s=docs/specs/038-diagnostic-codes; mkdir -p $s scripts/docs/data
printf 'group\thundred\ttitle\n230\ttypes\tt\n590\tlints\tl\n900\tinternal\ti\n' > scripts/docs/data/diagnostic-groups.tsv
printf 'old\tnew\tname\n2202\t2300\tTypeMismatch\n2203\t2303\tA\n2304\tretired\tB\n5001\t5901\tC\n4001\t9000\tD\n' > $s/038-map.tsv
printf '    .typeMismatch => "BYN2202",\n    .x => "BYN2305",\n' >> src/semantics/codes.byn
git add -A; git commit -qm map
g() { bash "$a" diag "$@" --for g; }
[ "$(g --group 230)" = 2305 ] || fail "group: 2303 is mapped and 2304 retired, an old BYN2305 is not a new number"
[ "$(g --group 230)" = 2306 ] || fail "group: a reserved number was reissued"
[ "$(g --group 230 --digit 1)" = 2301 ] || fail "group: --digit 1"
rc=0; g --group 230 --digit 0 || rc=$?; [ $rc = 1 ] || fail "group: a taken general number exited $rc"
[ "$(g --group 590)" = 5902 ] || fail "group: a lint group runs from 1"
[ "$(g --group 900)" = 9003 ] || fail "group: area 9 runs from 3"
rc=0; g --group 590 --digit 1 || rc=$?; [ $rc = 1 ] || fail "group: a lint group has no reserved digits, exited $rc"
rc=0; g --group 231 || rc=$?; [ $rc = 1 ] || fail "group: an undeclared group exited $rc"
rc=0; g --group 230 --range 1-2 || rc=$?; [ $rc = 2 ] || fail "group with a range exited $rc"
printf '    .typeMismatch => "BYN2300",\n    .y => "BYN2307",\n' > src/semantics/codes.byn
git checkout -q dev; git commit -qam applied; git branch -qD worker/x
[ "$(g --group 230)" = 2308 ] || fail "group: after the renumbering a live code is taken"
[ "$(g --group 230)" = 2309 ] || fail "group: the last free number"
rc=0; g --group 230 || rc=$?; [ $rc = 1 ] || fail "group: a full group exited $rc"
echo "alloc-id.test: ok"

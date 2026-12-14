#!/bin/bash
# Smoke test (with the T28 review brief's paths and filter): the brief for T10 carries its task text, its 010-api.md entry points and a guard line on the given base.
set -e
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
cd "$(dirname "$0")/../.."
# an open task with no range gets one assigned (below); these runs must not record one in the main checkout's tmp/q-ranges.tsv
export BAYAN_QRANGES=$PWD/tmp/wave-brief-q-ranges.tsv; rm -f "$BAYAN_QRANGES"
BAYAN_BASE=test-base bash scripts/bayan-tool.sh wave-brief . T10 > /dev/null
b=tmp/010-t10/prompt.md
grep -q '^- \[.\] T10 ' $b || { echo "FAIL: task text missing"; exit 1; }
grep -q '^- T10 manifest.byn: ' $b || { echo "FAIL: api entry points missing"; exit 1; }
grep -q 'bash scripts/selfhost/guard.sh --base test-base ' $b || { echo "FAIL: guard line missing"; exit 1; }
grep '^bash scripts/selfhost/guard.sh' $b | grep -q -- '--mutate' && { echo "FAIL: guard line still mutates (decision 2026-11-01)"; exit 1; }
grep -q '## Bayan cheat sheet' $b || { echo "FAIL: cheat sheet missing"; exit 1; }
bash scripts/bayan-tool.sh wave-brief . T17 > /dev/null
grep -q "allow '[^']*,src/parser/literals.byn," tmp/010-t17/prompt.md || { echo "FAIL: a src/ path is not kept as is"; exit 1; }
grep -q "src/semantics/src/" tmp/010-t17/prompt.md && { echo "FAIL: src/ path prefixed twice"; exit 1; }
bash scripts/bayan-tool.sh wave-brief . T28 > /dev/null
grep -q "allow '[^']*,docs/specs/010-self-hosted-semantics/010-api.md," tmp/010-t28/prompt.md || { echo "FAIL: a rooted docs/ path is not kept as is"; exit 1; }
grep -q "allow '[^']*,tests/cases/diag/generic-guard-mutate-rebind.diag," tmp/010-t28/prompt.md || { echo "FAIL: a rooted tests/ path is not kept as is"; exit 1; }
grep -q "csharp/tests/Bayan.Tests/tests/\|src/semantics/tests/" tmp/010-t28/prompt.md && { echo "FAIL: rooted path prefixed"; exit 1; }
grep -q "^bash scripts/selfhost/guard.sh .*--filter 'FullyQualifiedName~SelfhostSemantics' " tmp/010-t28/prompt.md || { echo "FAIL: T28 guard does not cover every SelfhostSemantics class"; exit 1; }
bash scripts/bayan-tool.sh review-brief . T28 > /dev/null
grep -q "src/semantics/src/\|src/semantics/tests/\|csharp/tests/Bayan.Tests/tests/" tmp/010-t28/review.md && { echo "FAIL: review brief prefixes a rooted path"; exit 1; }
grep -q '`tests/cases/diag/generic-guard-mutate-rebind.diag`' tmp/010-t28/review.md || { echo "FAIL: review brief drops a rooted tests/ path"; exit 1; }
grep -q 'filter "FullyQualifiedName~SelfhostSemantics"`' tmp/010-t28/review.md || { echo "FAIL: T28 review runs a test class that does not exist"; exit 1; }
grep -q "allow '[^']*,work/todo.md," tmp/010-t28/prompt.md || { echo "FAIL: T28 guard does not allow work/todo.md"; exit 1; }
bash scripts/bayan-tool.sh review-brief . T17 > /dev/null
grep -q '`src/parser/literals.byn`' tmp/010-t17/review.md || { echo "FAIL: review brief does not keep a src/ path as is"; exit 1; }
grep -q "src/semantics/src/" tmp/010-t17/review.md && { echo "FAIL: review brief prefixes a src/ path twice"; exit 1; }
bash scripts/bayan-tool.sh review-brief . T31 > /dev/null
grep -q 'filter "FullyQualifiedName~SelfhostSemanticsNoPanicLawTests"`' tmp/010-t31/review.md || { echo "FAIL: T31 review does not run its own test class"; exit 1; }
bash scripts/bayan-tool.sh wave-brief . T30 > /dev/null; bash scripts/bayan-tool.sh review-brief . T30 > /dev/null
grep -q "guard.sh .* --filter 'Law=L022' --task T30" tmp/010-t30/prompt.md || { echo "FAIL: a law-enact task's guard does not run its law's proof"; exit 1; }
grep -q 'filter "Law=L022"`' tmp/010-t30/review.md || { echo "FAIL: a law-enact task's review does not run its law's proof"; exit 1; }
bash scripts/bayan-tool.sh wave-brief . T33 > /dev/null
grep -q "guard.sh --base [^ ]* --allow 'docs/bayan-questions.md,CHANGELOG.md,work/todo.md,docs/specs/010-self-hosted-semantics/010-spec.md,docs/specs/010-self-hosted-semantics/010-tasks.md' --filter 'FullyQualifiedName~SelfhostSemanticsApiTests' --task T33" tmp/010-t33/prompt.md || { echo "FAIL: a docs task's guard lacks its root and spec files once each, or runs no test"; grep guard.sh tmp/010-t33/prompt.md; exit 1; }
bash scripts/bayan-tool.sh review-brief . T33 > /dev/null
grep -q 'filter "FullyQualifiedName~SelfhostSemanticsApiTests"`' tmp/010-t33/review.md || { echo "FAIL: a docs task's review runs no test"; exit 1; }
# Row 011 (specs.tsv): bare .byn names resolve under src/emitter/, the guard line takes the row's base, test class and --spec, the brief goes to tmp/011-<t>/.
bash scripts/bayan-tool.sh wave-brief . T3 --spec 011 > /dev/null
grep -q "^bash scripts/selfhost/guard.sh --base feat/011-self-hosted-emitter --allow 'src/emitter/lowerstmt.byn,src/emitter/lower.byn,src/tests/SelfhostEmitterT3Tests.cs,docs/bayan-questions.md,docs/specs/011-self-hosted-emitter/011-tasks.md' --filter 'FullyQualifiedName~SelfhostEmitterT3Tests' --task T3 --spec 011\$" tmp/011-t3/prompt.md || { echo "FAIL: the 011 guard line"; grep '^bash scripts/selfhost/guard.sh' tmp/011-t3/prompt.md; exit 1; }
bash scripts/bayan-tool.sh review-brief . T3 --spec 011 > /dev/null
grep -q 'filter "FullyQualifiedName~SelfhostEmitterT3Tests"`' tmp/011-t3/review.md || { echo "FAIL: the 011 review filter"; exit 1; }
# every test class a 011 task owns is in its guard and review filter; T21 also runs the SelfhostSemantics* classes (Q870)
bash scripts/bayan-tool.sh wave-brief . T6 --spec 011 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/011-t6/prompt.md | grep -q -- "--filter 'FullyQualifiedName~SelfhostEmitterT6Tests|FullyQualifiedName~SelfhostEmitterT8Tests' " || { echo "FAIL: a second owned test class is not in the guard filter"; grep '^bash scripts/selfhost/guard.sh' tmp/011-t6/prompt.md; exit 1; }
bash scripts/bayan-tool.sh review-brief . T6 --spec 011 > /dev/null
grep -q 'filter "FullyQualifiedName~SelfhostEmitterT6Tests|FullyQualifiedName~SelfhostEmitterT8Tests"`' tmp/011-t6/review.md || { echo "FAIL: a second owned test class is not in the review filter"; exit 1; }
bash scripts/bayan-tool.sh wave-brief . T21 --spec 011 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/011-t21/prompt.md | grep -q -- "--filter 'FullyQualifiedName~SelfhostEmitterT21Tests|FullyQualifiedName~SelfhostSemantics' " || { echo "FAIL: the T21 guard does not count the SelfhostSemantics tests"; exit 1; }
# T13 (integration) also runs every SelfhostEmitter* class (Q886); T14 owns law pages and tests, and every one of its test classes gates it
bash scripts/bayan-tool.sh wave-brief . T13 T14 --spec 011 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/011-t13/prompt.md | grep -q -- "|FullyQualifiedName~SelfhostEmitter' " || { echo "FAIL: the T13 guard does not count every SelfhostEmitter class"; exit 1; }
grep '^bash scripts/selfhost/guard.sh' tmp/011-t14/prompt.md | grep -q -- "--filter 'FullyQualifiedName~SelfhostEmitterEquivalenceLawTests|FullyQualifiedName~SelfhostEmitterNoPanicLawTests|FullyQualifiedName~SelfhostEmitterSpeedTests' " || { echo "FAIL: a task with law pages and tests is not gated by every test class"; grep '^bash scripts/selfhost/guard.sh' tmp/011-t14/prompt.md; exit 1; }
# a task naming its test file only as csharp/tests/Bayan.Tests/X.cs (012 T4) is gated by that class, not by <prefix><n>Tests (Q945)
bash scripts/bayan-tool.sh wave-brief . T4 --spec 012 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/012-t4/prompt.md | grep -q -- "--filter 'FullyQualifiedName~SelfhostDriverRuntimeTests' " || { echo "FAIL: a test file named with its directory does not gate the task"; exit 1; }
bash scripts/bayan-tool.sh review-brief . T14 --spec 011 > /dev/null
grep -q 'filter "FullyQualifiedName~SelfhostEmitterEquivalenceLawTests|FullyQualifiedName~SelfhostEmitterNoPanicLawTests|FullyQualifiedName~SelfhostEmitterSpeedTests"`' tmp/011-t14/review.md || { echo "FAIL: the T14 review does not run every test class"; exit 1; }
# a 011 law-enact task line without covers: (T17) still yields its law's proof as the guard filter.
bash scripts/bayan-tool.sh wave-brief . T17 --spec 011 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/011-t17/prompt.md | grep -q -- "--allow 'docs/laws/024-emitter-equivalence.md,.* --filter 'Law=L024' " || { echo "FAIL: a task line without covers: has no guard line"; grep '^bash scripts/selfhost/guard.sh' tmp/011-t17/prompt.md; exit 1; }
# a .txt file in a task's files (T12's tests/windows-known-failures.txt) is in its allow list.
bash scripts/bayan-tool.sh wave-brief . T12 --spec 011 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/011-t12/prompt.md | grep -q ",tests/windows-known-failures.txt," || { echo "FAIL: a .txt task file is not in the guard's allow list"; grep '^bash scripts/selfhost/guard.sh' tmp/011-t12/prompt.md; exit 1; }
# Row 010 is byte-for-byte what it was before specs.tsv: the briefs of the commit before the row table (8dae45cc) against this tree's, for T43
# (skipped when that commit is not in this clone, e.g. a depth-1 checkout).
old=8dae45cc
if git cat-file -e $old:scripts/selfhost/wave-brief.py 2> /dev/null; then
  mkdir -p tmp/wave-brief-old
  here="$PWD/scripts/selfhost"
  # the reviewer is now the port (spec 015 T3): the old brief names it as this tree's does; the old review brief is the deleted Python script.
  # The questions moved out of docs/bayan-handoff.md into docs/bayan-questions.md (2026-11-14): the old briefs read and name the new file.
  git show $old:scripts/selfhost/wave-brief.py | sed -e "s|^HERE = .*|HERE = '$here'|" -e 's|(`scripts/selfhost/review-brief\.py`)|(`bash scripts/bayan-tool.sh review-brief`)|' \
    -e 's|docs/bayan-handoff\.md|docs/bayan-questions.md|g' > tmp/wave-brief-old/wave-brief.py
  rb=scripts/selfhost/review-brief
  git show "$old:$rb.py" | sed -e 's|docs/bayan-handoff\.md|docs/bayan-questions.md|g' > tmp/wave-brief-old/reviewer.py
  python3 -I tmp/wave-brief-old/wave-brief.py . T43 > /dev/null; python3 -I tmp/wave-brief-old/reviewer.py . T43 > /dev/null
  cp tmp/010-t43/prompt.md tmp/wave-brief-old/prompt.md; cp tmp/010-t43/review.md tmp/wave-brief-old/review.md
  # plan 017 moved the tree (src/ → csharp/, selfhost/ → src/, the Bayan compiler's tests → src/tests/): the old briefs get the same mapping, but for the quoted task line (the tasks file keeps its history)
  perl -i -pe 'next if /^- \[[ x]\] T\d+ /; s{(?<![\w.-])src/runtime\b}{runtime}g; s{(?<![\w.-])tests/native\b}{runtime/tests}g; s{(?<![\w.-])tests/Bayan\.Tests/Selfhost}{src/tests/Selfhost}g;
    s{(?<![\w.-])tests/Bayan\.Tests\b}{csharp/tests/Bayan.Tests}g; s{(?<![\w.-])src/Bayan\.}{csharp/Bayan.}g; s{(?<![\w.-])(?<!scripts/)selfhost/}{src/}g' \
    tmp/wave-brief-old/prompt.md tmp/wave-brief-old/review.md
  bash scripts/bayan-tool.sh wave-brief . T43 > /dev/null; bash scripts/bayan-tool.sh review-brief . T43 > /dev/null
  cmp -s tmp/wave-brief-old/prompt.md tmp/010-t43/prompt.md || { echo "FAIL: the 010 T43 writer brief changed"; exit 1; }
  # the one intended change since: the cite-format paragraph (50d0eed7), which preflight.sh checks on every spec's land, 010 too
  grep -v '^Cite format (`scripts/selfhost/preflight.sh`' tmp/010-t43/review.md | cat -s > tmp/wave-brief-old/review-now.md
  cat -s tmp/wave-brief-old/review.md > tmp/wave-brief-old/review-then.md
  grep -q '^Cite format (`scripts/selfhost/preflight.sh`' tmp/010-t43/review.md || { echo "FAIL: the 010 T43 review brief lost the cite format"; exit 1; }
  cmp -s tmp/wave-brief-old/review-then.md tmp/wave-brief-old/review-now.md || { echo "FAIL: the 010 T43 review brief changed"; exit 1; }
  rm -rf tmp/wave-brief-old
fi
# a C runtime source named in a task line (012 T16, runtime/bayan-rt.c) is in its guard --allow
bash scripts/bayan-tool.sh wave-brief . T16 --spec 012 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/012-t16/prompt.md | grep -q 'runtime/bayan-rt.h,runtime/bayan-rt.c,' || { echo "FAIL: a .c file is not in the guard --allow"; exit 1; }
# a scripts/ shell file named in a task line (017 T16, scripts/release/memory-gate.sh) is in its guard --allow
bash scripts/bayan-tool.sh wave-brief . T16 --spec 017 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/017-t16/prompt.md | grep -q ',scripts/release/memory-gate.sh,scripts/release/memory-gate.test.sh,' || { echo "FAIL: a scripts/ .sh file is not in the guard --allow"; exit 1; }
# a .github/ workflow named in a task line (017 T17, .github/workflows/release.yml) is in its guard --allow
bash scripts/bayan-tool.sh wave-brief . T17 --spec 017 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/017-t17/prompt.md | grep -q -- "--allow '[^']*\.github/workflows/release\.yml" || { echo "FAIL: a .github/ workflow is not in the guard --allow"; exit 1; }
# a docs-only task outside 010 (017 T18) is gated by the cross-cutting classes, not a missing <prefix>T<n>Tests class; a code task keeps its class
bash scripts/bayan-tool.sh wave-brief . T18 --spec 017 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/017-t18/prompt.md | grep -q -- "--filter 'FullyQualifiedName~CInventoryTests|FullyQualifiedName~SelfhostDriverT8Tests|FullyQualifiedName~SelfhostDriverRuntimeTests'" || { echo "FAIL: a docs-only task is not gated by the cross-cutting classes"; exit 1; }
grep '^bash scripts/selfhost/guard.sh' tmp/017-t17/prompt.md | grep -qv -- "--filter 'FullyQualifiedName~CInventoryTests|" || { echo "FAIL: a task with code took the docs-only filter"; exit 1; }
# a top-level bootstrap/ file (012 T6) is in its guard --allow
bash scripts/bayan-tool.sh wave-brief . T6 --spec 012 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/012-t6/prompt.md | grep -q 'bootstrap/bayan.c,bootstrap/bayan-rt.h,bootstrap/bayan-rt.c,bootstrap/README.md,' || { echo "FAIL: a bootstrap/ file is not in the guard --allow"; exit 1; }
# Question ranges (012 plan D6), on a fixture repo: an open task with no range in its line gets the five numbers after the highest
# Question in docs/bayan-questions.md, any local branch's copy of it, any tasks-file range and any range already in tmp/q-ranges.tsv; a second
# brief for it reuses the row; briefs written at once do not overlap; a range in the task line is kept and not recorded;
# a ticked task gets none; the 012 brief tells the writer to run preflight.sh, the 010 brief does not.
here=$PWD; q=$here/tmp/wave-brief-q; rm -rf "$q"; mkdir -p "$q/docs/specs/012-self-hosted-bootstrap" "$q/docs/specs/011-self-hosted-emitter"
( cd "$q"; git init -q -b base
  printf '1005. a\n1007. b\n' > docs/bayan-questions.md
  printf -- '- [ ] T90 a — files: `x.byn` — covers: R1\n' > docs/specs/011-self-hosted-emitter/011-tasks.md
  : > docs/specs/012-self-hosted-bootstrap/012-plan.md
  for n in 91 92 93 94 95; do printf -- '- [ ] T%s t — files: `src/driver/t%s.byn` — covers: R1\n' $n $n; done > docs/specs/012-self-hosted-bootstrap/012-tasks.md
  printf -- '- [ ] T96 t — files: `t.byn` — covers: R1 — Questions Q1100–Q1104\n- [x] T97 t — files: `t.byn` — covers: R1\n- [x] T98 t — files: `src/semantics/{compile,types}.byn`, `x.byn` — covers: R1\n' >> docs/specs/012-self-hosted-bootstrap/012-tasks.md
  git add -A; git commit -qm "test: base"; git switch -q -c other; printf '1012. c\n' >> docs/bayan-questions.md; git commit -qam "test: other"; git switch -q base )
export BAYAN_QRANGES=$q/tmp/q-ranges.tsv
bash scripts/bayan-tool.sh wave-brief "$q" T96 --spec 012 > /dev/null
grep -q 'Questions Q1100–Q1104 only' "$q/tmp/012-t96/prompt.md" || { echo "FAIL: a range in the task line is not the brief's"; exit 1; }
[ ! -f "$BAYAN_QRANGES" ] || { echo "FAIL: a range in the task line was recorded"; exit 1; }
bash scripts/bayan-tool.sh review-brief "$q" T96 --spec 012 > /dev/null
grep -q 'and Questions Q1100–Q1104 in' "$q/tmp/012-t96/review.md" || { echo "FAIL: the review brief does not read a 4-digit range"; exit 1; }
bash scripts/bayan-tool.sh wave-brief "$q" T91 --spec 012 > /dev/null
grep -q 'Questions Q1105–Q1109 only' "$q/tmp/012-t91/prompt.md" || { echo "FAIL: the range is not the block after the highest Question, branch or tasks range"; grep -o 'Questions Q[^ ]* only' "$q/tmp/012-t91/prompt.md"; exit 1; }
bash scripts/bayan-tool.sh wave-brief "$q" T91 --spec 012 > /dev/null
[ "$(grep -c '^012	T91	1105	1109$' "$BAYAN_QRANGES")" = 1 ] && grep -q 'Questions Q1105–Q1109 only' "$q/tmp/012-t91/prompt.md" || { echo "FAIL: a second brief does not reuse the recorded range"; cat "$BAYAN_QRANGES"; exit 1; }
bash scripts/bayan-tool.sh review-brief "$q" T91 --spec 012 > /dev/null
grep -q 'and Questions Q1105–Q1109 in' "$q/tmp/012-t91/review.md" || { echo "FAIL: the review brief does not read the range from q-ranges.tsv"; exit 1; }
perl -i -pe 's/ — Questions Q1100–Q1104//' "$q/docs/specs/012-self-hosted-bootstrap/012-tasks.md"
bash scripts/bayan-tool.sh wave-brief "$q" T92 --spec 012 > /dev/null
grep -q 'Questions Q1110–Q1114 only' "$q/tmp/012-t92/prompt.md" || { echo "FAIL: a range already recorded is not skipped"; exit 1; }
printf '1200. d\n' >> "$q/docs/bayan-questions.md"
# The Q1140 lock (spec 015 T15 part 2b) around q-ranges.tsv: <q-ranges.tsv>.lock, a directory holding `pid`.
# (1) contended: while another holder has the lock, three briefs written at once each see it held (`.alreadyExists`) and
# wait; once it is released they take it in turn, and their ranges do not overlap. These runs use the tool built once with
# the pin: `bayan run` hands on the program's stderr only when it ends, and the waiting line is needed while it waits.
pinned=$(bash scripts/pinned-bayan.sh); "$pinned" build tools/wave-brief.byn -o "$q/wave-brief" > /dev/null
wb() { BAYAN_REPO_ROOT=$here "$q/wave-brief" "$@"; }
lock=$BAYAN_QRANGES.lock; mkdir "$lock"; printf holder > "$lock/pid"
for n in 93 94 95; do wb "$q" T$n --spec 012 > /dev/null 2> "$q/err$n" & done
for i in $(seq 1 600); do [ "$(cat "$q"/err9[345] 2> /dev/null | grep -c 'is held by another run; waiting')" = 3 ] && break; sleep 0.1; done
[ "$(cat "$q"/err9[345] | grep -c "^wave-brief: $lock is held by another run; waiting\$")" = 3 ] || { echo "FAIL: a brief did not wait for a held lock"; cat "$q"/err9[345]; exit 1; }
! grep -q 'T9[345]' "$BAYAN_QRANGES" && [ "$(cat "$lock/pid")" = holder ] || { echo "FAIL: a brief wrote q-ranges.tsv or took the lock while another held it"; exit 1; }
rm -r "$lock"; wait
r=$(awk -F'\t' '$2 ~ /^T9[345]$/ { print $3 "-" $4 }' "$BAYAN_QRANGES" | sort | tr '\n' ' ')
[ "$r" = "1201-1205 1206-1210 1211-1215 " ] || { echo "FAIL: briefs written at once overlap or skip ($r)"; cat "$BAYAN_QRANGES"; exit 1; }
# (2) release: no lock or temp directory is left beside the table
[ "$(ls -A "$q/tmp" | grep -c '^q-ranges\.tsv\.')" = 0 ] || { echo "FAIL: a lock or temp file is left"; ls -A "$q/tmp"; exit 1; }
# (3) stale takeover: a lock older than 10 minutes with a dead pid is taken over; while the brief holds it (seen from a git
# stub, as `taken` runs git under the lock for a task with no row yet) it holds the taker's pid, not the dead one
mkdir "$lock"; printf 999999999 > "$lock/pid"; touch -t 202001010000 "$lock"  # -t, not GNU -d: BSD touch on macOS
realgit=$(command -v git); mkdir -p "$q/bin"
printf '#!/bin/bash\ncase " $* " in *" for-each-ref "*) cat "%s/pid" > "%s/seen" ;; esac\nexec "%s" "$@"\n' "$lock" "$q" "$realgit" > "$q/bin/git"; chmod +x "$q/bin/git"
printf -- '- [ ] T88 t — files: `t.byn` — covers: R1\n' >> "$q/docs/specs/012-self-hosted-bootstrap/012-tasks.md"
PATH="$q/bin:$PATH" wb "$q" T88 --spec 012 > /dev/null 2> "$q/err"
grep -qx "wave-brief: took over the stale lock $lock (owner 999999999, older than 10 minutes)" "$q/err" || { echo "FAIL: a stale lock was not taken over"; cat "$q/err"; exit 1; }
[ -s "$q/seen" ] && [ "$(cat "$q/seen")" != 999999999 ] || { echo "FAIL: the taken-over lock does not hold the taker's pid ($(cat "$q/seen" 2> /dev/null))"; exit 1; }
[ "$(ls -A "$q/tmp" | grep -c '^q-ranges\.tsv\.')" = 0 ] || { echo "FAIL: a lock or temp directory is left after a takeover"; ls -A "$q/tmp"; exit 1; }
# (4) live lock: one younger than 10 minutes is not taken over (also the `test` blocks of tools/wave-brief.byn, with a failed
# verify renamed back)
mkdir "$lock"; printf holder > "$lock/pid"
wb "$q" T93 --spec 012 > /dev/null 2> "$q/err" & pid=$!
for i in $(seq 1 600); do grep -q 'waiting' "$q/err" 2> /dev/null && break; sleep 0.1; done
sleep 1; [ "$(cat "$lock/pid")" = holder ] && ! grep -q 'took over' "$q/err" || { echo "FAIL: a live lock was taken over"; cat "$q/err"; exit 1; }
rm -r "$lock"; wait $pid || { echo "FAIL: the brief failed once the live lock was released"; cat "$q/err"; exit 1; }
"$pinned" test tools/wave-brief.byn --only Q1140 > "$q/blocks" 2>&1 || { echo "FAIL: the Q1140 test blocks of tools/wave-brief.byn"; cat "$q/blocks"; exit 1; }
bash scripts/bayan-tool.sh wave-brief "$q" T97 --spec 012 > /dev/null
grep -q 'Questions in your range only' "$q/tmp/012-t97/prompt.md" && ! grep -q 'T97' "$BAYAN_QRANGES" || { echo "FAIL: a ticked task got a range"; exit 1; }
mkdir -p "$q/docs/decisions"; printf '| Q1220 | t | answered | not recorded | general |\n' > "$q/docs/decisions/2026-11-14-004-answered-questions.md"
printf -- '- [ ] T99 t — files: `t.byn` — covers: R1\n' >> "$q/docs/specs/012-self-hosted-bootstrap/012-tasks.md"
bash scripts/bayan-tool.sh wave-brief "$q" T99 --spec 012 > /dev/null
grep -q 'Questions Q1221–Q1225 only' "$q/tmp/012-t99/prompt.md" || { echo "FAIL: a number only in the answered-questions file is handed out again"; grep -o 'Questions Q[^ ]* only' "$q/tmp/012-t99/prompt.md"; exit 1; }
grep -qF 'bash scripts/selfhost/preflight.sh 012 T91 "$(git rev-parse --abbrev-ref HEAD)"' "$q/tmp/012-t91/prompt.md" || { echo "FAIL: the 012 brief does not tell the writer to run preflight.sh"; exit 1; }
grep -q 'preflight.sh' tmp/010-t10/prompt.md && { echo "FAIL: the 010 brief names preflight.sh"; exit 1; }
# a brace list in a files list (012 T18) is one name per alternative in the guard's --allow (which splits on commas)
bash scripts/bayan-tool.sh wave-brief "$q" T98 --spec 012 > /dev/null
grep '^bash scripts/selfhost/guard.sh' "$q/tmp/012-t98/prompt.md" | grep -q -- "--allow 'src/semantics/compile.byn,src/semantics/types.byn,src/driver/x.byn," || { echo "FAIL: a brace list is not expanded in --allow"; grep '^bash scripts/selfhost/guard.sh' "$q/tmp/012-t98/prompt.md"; exit 1; }
# two test files of a task declaring the same class (as C# partial classes do) name it once in the filter
mkdir -p "$q/src/tests"; printf 'public class DupTests {}\n' > "$q/src/tests/DupATests.cs"; printf 'public partial class DupTests {}\n' > "$q/src/tests/DupBTests.cs"
printf -- '- [ ] T89 t — files: `src/driver/t89.byn`, `src/tests/DupATests.cs`, `src/tests/DupBTests.cs` — covers: R1 — Questions Q1300–Q1304\n' >> "$q/docs/specs/012-self-hosted-bootstrap/012-tasks.md"
bash scripts/bayan-tool.sh wave-brief "$q" T89 --spec 012 > /dev/null
grep '^bash scripts/selfhost/guard.sh' "$q/tmp/012-t89/prompt.md" | grep -q -- "--filter 'FullyQualifiedName~DupTests' " || { echo "FAIL: a class two test files declare is not named once in the filter"; grep '^bash scripts/selfhost/guard.sh' "$q/tmp/012-t89/prompt.md"; exit 1; }
# a file declaring another class (as SelfhostDriverInventoryTests.cs held SelfhostDriverT8Tests for 012 T8, until 019b
# removed csharp/) is gated by that class
printf 'public class InventoryT87Tests {}\n' > "$q/src/tests/InventoryTests.cs"
printf -- '- [ ] T87 t — files: `src/driver/t87.byn`, `src/tests/InventoryTests.cs` — covers: R1 — Questions Q1305–Q1309\n' >> "$q/docs/specs/012-self-hosted-bootstrap/012-tasks.md"
bash scripts/bayan-tool.sh review-brief "$q" T87 --spec 012 > /dev/null
grep -q 'filter "FullyQualifiedName~InventoryT87Tests"`' "$q/tmp/012-t87/review.md" || { echo "FAIL: the review filter is the file name, not the class it declares"; grep -o 'filter "[^"]*"' "$q/tmp/012-t87/review.md"; exit 1; }
bash scripts/bayan-tool.sh wave-brief "$q" T87 --spec 012 > /dev/null
grep '^bash scripts/selfhost/guard.sh' "$q/tmp/012-t87/prompt.md" | grep -q -- "--filter 'FullyQualifiedName~InventoryT87Tests' " || { echo "FAIL: the guard filter is the file name, not the class it declares"; grep '^bash scripts/selfhost/guard.sh' "$q/tmp/012-t87/prompt.md"; exit 1; }
rm -rf "$q"
# 012 T17 names its test files with their directory: its review runs those classes, not SelfhostDriverT17Tests (no such class)
bash scripts/bayan-tool.sh review-brief . T17 --spec 012 > /dev/null
grep -q 'filter "FullyQualifiedName~SelfhostDriverRuntimeTests|FullyQualifiedName~StdEnvTests|FullyQualifiedName~StdFsTests"`' tmp/012-t17/review.md || { echo "FAIL: the 012 T17 review filter is not its files' classes"; grep -o 'filter "[^"]*"' tmp/012-t17/review.md; exit 1; }
rm -f "$here/tmp/wave-brief-q-ranges.tsv"
# golden expected files named in a task line (014 T6) are in its guard --allow
bash scripts/bayan-tool.sh wave-brief . T6 --spec 014 > /dev/null
grep '^bash scripts/selfhost/guard.sh' tmp/014-t6/prompt.md | grep -q 'tests/cases/run/path-full-path-empty.exitcode,.*tests/cases/emit/run-c.sha256' || { echo "FAIL: golden expected files are not in the guard --allow"; exit 1; }
bash -n scripts/selfhost/guard.sh
echo PASS

#!/bin/bash
# A Question citation fixed in the working tree after a commit that had it wrong is checked as it stands now.
# A ctx.byn line committed outside the task's section and removed again in the working tree is not reported.
# A task that adds its own `// ── Tn state` header with its fields stays inside its section; another task's edit there does not.
# A cited directory path resolves exactly, a bare basename keeps the owned/semantics lookup, a missing path is reported.
# The 011 oracles (the C# parser, the harness over the C# CLI) pass the oracle check; a test class with no C# call fails it.
set -e
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "$0")/../.." && pwd)"
r="$root/tmp/guard-checks-test"
rm -rf "$r" && mkdir -p "$r/src/semantics" "$r/src/parser" "$r/docs" && cd "$r"
git init -q -b fixture
printf 'void f() {\n    let x = 1\n}\n' > src/semantics/a.byn
printf 'x\nlet y = 2\n' > src/parser/e.byn
printf '# Handoff\n' > docs/bayan-questions.md
printf 'struct Ctx {\n    // ── T99 state\n    a: int\n    // ── T98 state\n}\n' > src/semantics/ctx.byn
git add -A && git commit -qm "test: base" && git branch -q base
printf '# Handoff\n900. T99 cites a.byn:9 `let x = 1`. Open.\n' > docs/bayan-questions.md
git commit -qam "test: stale"
printf '# Handoff\n900. T99 cites a.byn:2 `let x = 1`. Open.\n- **T99** landed.\n' > docs/bayan-questions.md
out=$(bash "$root/scripts/bayan-tool.sh" guard-checks base T99 'src/semantics/a.byn,docs/bayan-questions.md' || true)
cp src/semantics/ctx.byn ctx.orig
printf 'struct Ctx {\n    stray: int\n    // ── T99 state\n    a: int\n    // ── T98 state\n}\n' > src/semantics/ctx.byn
git commit -qm "test: stray ctx line" -- src/semantics/ctx.byn; mv ctx.orig src/semantics/ctx.byn
out3=$(bash "$root/scripts/bayan-tool.sh" guard-checks base T99 'src/semantics/a.byn,docs/bayan-questions.md' || true)
printf '# Handoff\n901. T99 cites `src/parser/e.byn:2` `let y = 2`, a.byn:2 `let x = 1`, src/parser/nope.byn:3.\n- **T99** landed.\n' > docs/bayan-questions.md
out2=$(bash "$root/scripts/bayan-tool.sh" guard-checks base T99 'src/semantics/a.byn,docs/bayan-questions.md' || true)
cp src/semantics/ctx.byn ctx.orig
printf 'struct Ctx {\n    // ── T99 state\n    a: int\n    // ── T98 state\n    // ── T97 state\n    b: int\n}\n' > src/semantics/ctx.byn
out4=$(bash "$root/scripts/bayan-tool.sh" guard-checks base T97 'src/semantics/a.byn,docs/bayan-questions.md' || true)
out5=$(bash "$root/scripts/bayan-tool.sh" guard-checks base T98 'src/semantics/a.byn,docs/bayan-questions.md' || true)
mv ctx.orig src/semantics/ctx.byn
mkdir -p csharp/tests/Bayan.Tests
printf 'class P { void F() { var tree = SyntaxTree.Parse(SourceText.FromFile(f)); } }\n' > csharp/tests/Bayan.Tests/ParseOracleTests.cs
printf 'class S { void F() { SelfhostEmitterHarness.SameAsCli("n", ["build"], [m]); } }\n' > csharp/tests/Bayan.Tests/CliOracleTests.cs
printf 'class N { void F() { Assert.Equal("1", Run()); } }\n' > csharp/tests/Bayan.Tests/NoOracleTests.cs
out6=$(bash "$root/scripts/bayan-tool.sh" guard-checks base T99 'src/semantics/a.byn,csharp/tests/Bayan.Tests/ParseOracleTests.cs,csharp/tests/Bayan.Tests/CliOracleTests.cs,csharp/tests/Bayan.Tests/NoOracleTests.cs' 011 || true)
rm -rf "$r"
if grep -q 'a.byn:9' <<<"$out"; then echo "FAIL: stale committed citation reported"; exit 1; fi
if grep -q 'Progress log' <<<"$out"; then echo "FAIL: working-tree Progress log entry not seen"; exit 1; fi
if grep -q '^ctx:' <<<"$out3"; then echo "FAIL: ctx.byn line removed in the working tree still reported"; echo "$out3"; exit 1; fi
if grep -q 'e.byn:2' <<<"$out2"; then echo "FAIL: directory-path citation not resolved exactly"; echo "$out2"; exit 1; fi
if grep -q ' a.byn:2' <<<"$out2"; then echo "FAIL: bare basename citation not resolved"; echo "$out2"; exit 1; fi
grep -q 'nope.byn:3, but src/parser/nope.byn does not exist' <<<"$out2" || { echo "FAIL: missing cited path not reported"; echo "$out2"; exit 1; }
if grep -q '^ctx:' <<<"$out4"; then echo "FAIL: a task's own new section header reported"; echo "$out4"; exit 1; fi
grep -q '^ctx: ctx.byn:5-6 is outside' <<<"$out5" || { echo "FAIL: another task's section edit not reported"; echo "$out5"; exit 1; }
if grep -qE 'oracle: csharp/tests/Bayan.Tests/(Parse|Cli)OracleTests.cs never' <<<"$out6"; then echo "FAIL: a 011 oracle (C# parser, harness over the CLI) not recognized"; echo "$out6"; exit 1; fi
grep -q 'oracle: csharp/tests/Bayan.Tests/NoOracleTests.cs never runs' <<<"$out6" || { echo "FAIL: a test class with no C# call passed the oracle check"; echo "$out6"; exit 1; }
echo PASS

#!/bin/bash
# mutate-batch.sh on a tiny fixture with a stub driver under test (BAYAN_EXE: `bayan test tests/cases --only <selector>...` under
# BAYAN_SNAPSHOT records), a stub pinned `bayan` CLI and a stub `dotnet` that fails the test when called (spec 019 T48c: no dotnet),
# the way guard.test.sh stubs them, and a fixture tasks file: --list derives each file's `<kind>/<Class>/` selectors from the *Tests.cs classes of
# the tasks naming it (sorted union, a glob class skipped, a class of another family dropped, the family default when none is left, a bare basename when unique, a {a,b} path) and falls back to the
# directory default, an unknown directory fails naming it, unless --files leaves its file out, a src/driver file is routed to
# `bayan test --mutate src/driver` and its group not run; a family's files share one group, one union filter and one recording
# (Q910); --shard k/n puts each file in exactly one shard, --files then limits the files; the reports land in tmp/mutate-batch/<group>/; an empty baseline is filled, a higher score replaces a lower
# one, a drop fails naming the file with old and new score and leaves the baseline unchanged; a failed mutant 0, a missing CLI
# and a manifest-less recording fail naming the group, the other groups still raise the baseline; a failed group's reports are
# moved to rejected/ (a score drop moves every OK group's reports there too) and not matched by the merge job's glob; the copied reports' absolute
# paths (as bayan mutate writes them) are rewritten repo-root-relative, a path outside the root or one that is no file under the
# root or src/ fails the group naming the report; --files keeps the group's union filter; a score drop exits 1, a recording
# whose tests fail exits 4 naming every failed test, one that fails with none failed (a host crash) 3; a live tmp/mutate-batch.lock stops a second run (exit 3) and leaves it alone, a stale one is taken over, the lock is released; .github/workflows/mutation.yml: read-only permissions, no persisted credentials, a concurrency group, shards upload
# reports and not the baseline, a final job needing the shards merges all reports in one update, uploads the accepted reports, and documents applying the run.
# `bayan mutate` sees BAYAN_TEST_TIMEOUT_MS=1800000 when the caller has none and the caller's value when it has one; a mutant 0 that fails
# while the unmutated replay passes alone (a stub python3) is noted as passing alone under the limit, not as a replay mismatch (T48c).
# --jobs 1 (the default) passes no --jobs to `bayan mutate`, --jobs 3 passes `--jobs 3` with BAYAN_EXE naming the pinned bayan, --jobs 0 and
# --jobs x exit 2 naming the value; mutation.yml passes --jobs 4.
set -e
unset BAYAN_TEST_TIMEOUT_MS
root="$(cd "$(dirname "$0")/../.." && pwd)"
r="$root/tmp/mutate-batch-test"; aux="$root/tmp/mutate-batch-test-aux"
rm -rf "$r" "$aux" && mkdir -p "$r/src/semantics" "$r/src/parser" "$r/src/emitter/cprint" "$r/tests" "$aux/rep" "$aux/bin" && cd "$r"
for f in semantics/a semantics/b semantics/c parser/p emitter/e emitter/cprint/cp; do printf 'fn f() -> int {\n    return 1\n}\n' > src/$f.byn; done
cat > tasks.md <<'T'
# Tasks
- [x] T1 One — files: `a.byn`, `src/semantics/c.byn`, `SelfhostSemanticsATests.cs`, `SelfhostParserXTests.cs` (not `Other.cs`) — covers: R1 — after: none
  - files: `src/parser/p.byn` and `ZTests.cs` here is a detail line, not a task line
- [x] T2 Two — files: `src/semantics/{b,c}.byn`, `SelfhostSemanticsCTests.cs`, `SelfhostSemanticsBTests.cs`, `SelfhostSemanticsATests.cs`, `SelfhostSemanticsT*Tests.cs` — covers: R1
- [x] T3 Three — files: `src/parser/p.byn`, `SelfhostSemanticsATests.cs` — covers: R1
- [x] T4 Four — files: `src/emitter/cprint/cp.byn`, `SelfhostEmitterT9Tests.cs`, `SelfhostSemanticsT3Tests.cs` — covers: R1
T
printf '{ "version": 1, "files": {} }\n' > tests/quality-baseline.json
cp tests/quality-baseline.json "$aux/empty.json"
# stub dotnet: any call is logged in $AUX/dotnet-calls.txt and fails (T48c: the scripts call no dotnet)
cat > $aux/dotnet <<'STUB'
#!/bin/bash
echo "$*" >> $AUX/dotnet-calls.txt; exit 1
STUB
# stub driver under test (BAYAN_EXE): the recording `test tests/cases --only ...` under BAYAN_SNAPSHOT logs the files and selectors
# and writes a manifest; with $AUX/testfail it prints the golden runner's result lines of two failed cases, with $AUX/hostcrash none
cat > $aux/rec <<'STUB'
#!/bin/bash
[ "$1 $2" = "test tests/cases" ] && [ -n "${BAYAN_SNAPSHOT:-}" ] || { echo "rec: unexpected call: $*" >&2; exit 2; }
echo "$BAYAN_SNAPSHOT_FILES ${*:3}" >> $AUX/record.txt
[ -f $AUX/testfail ] && { printf 'passed sem/SelfhostSemanticsATests/ok\nfailed to start one worker\nfailed sem/SelfhostSemanticsDTests/format-round3\n    two runs differ\n  failed sem/x\ntimed out sem/SelfhostSemanticsETests/time\n    timed out after 60 s\n'; exit 1; }
[ -f $AUX/hostcrash ] && { printf 'bayan: test: the golden worker crashed\n'; exit 1; }
bn=$(basename "${BAYAN_SNAPSHOT_FILES%%,*}")
[ -f $AUX/nomanifest ] || { mkdir -p "$BAYAN_SNAPSHOT" $AUX/bin/$bn
  if [ -f $AUX/zerobuilds ] || [ -f "$AUX/zerobuilds-$bn" ]; then
    echo '{"version": 1, "builds": []}' > "$BAYAN_SNAPSHOT/manifest.json"
  else
    b=$(printf '{"binary": "%s", "sites": "%s"}' $AUX/bin/$bn/prog $AUX/bin/$bn/prog.sites.json)
    [ -f $AUX/twobuilds ] && b="$b, $(printf '{"binary": "%s", "sites": "%s"}' $AUX/bin/$bn/prog2 $AUX/bin/$bn/prog2.sites.json)"
    echo "{\"version\": 1, \"builds\": [$b]}" > "$BAYAN_SNAPSHOT/manifest.json"
  fi; }
exit 0
STUB
mkdir -p csharp/Bayan.Cli/bin/Debug/net10.0
cat > csharp/Bayan.Cli/bin/Debug/net10.0/bayan <<'STUB'
#!/bin/bash
# `run` is scripts/bayan-tool.sh running manifest-builds: one `binary<TAB>sites` line per build, a malformed manifest fails;
# the quality-baseline, report-paths, coverage-missing and mutate-plan tools run on the real pinned bayan ($REAL_BAYAN)
[ "$1" = run ] && case $2 in */quality-baseline.byn|*/report-paths.byn|*/coverage-missing.byn|*/mutate-plan.byn) exec "$REAL_BAYAN" "$@";; esac
[ "$1" = run ] && { m=${@: -1}; grep -q ']}$' "$m" || { echo "manifest-builds: $m: malformed" >&2; exit 1; }
  tr '{' '\n' < "$m" | sed -n 's/^"binary": "\([^"]*\)", "sites": "\([^"]*\)".*/\1 \2/p' | tr ' ' '\t'; exit 0; }
echo "${BAYAN_TEST_TIMEOUT_MS-unset}" > $AUX/mutate-timeout.txt
echo "$*" > $AUX/mutate-args.txt; echo "${BAYAN_EXE-unset}" > $AUX/mutate-exe.txt
bn=$(basename "$(dirname "$3")")
prog=$(basename "$3")
[ -f $AUX/rep/$bn-$prog.mismatch ] || [ -f $AUX/rep/$bn.mismatch ] && { echo "bayan: mutant 0 differs" >&2; exit 1; }
cat $AUX/rep/$bn.txt; cp $AUX/rep/$bn.json "$(dirname "$3")/bayan-quality.json"
exit 0
STUB
# stub python3: with $AUX/replayok the unmutated replay.py rerun passes; any other call runs the real python3
cat > $aux/python3 <<STUB
#!/bin/bash
[ -f \$AUX/replayok ] && case \$2 in */replay.py) exit 0;; esac
exec $(command -v python3) "\$@"
STUB
chmod +x $aux/dotnet $aux/rec $aux/python3 csharp/Bayan.Cli/bin/Debug/net10.0/bayan; export REAL_BAYAN=$(cd "$root" && env -u PINNED_BAYAN bash scripts/pinned-bayan.sh)
export AUX=$aux PINNED_BAYAN=$PWD/csharp/Bayan.Cli/bin/Debug/net10.0/bayan BAYAN_EXE=$aux/rec
# rep <file> <killed> <survived> <marked>: the stub report and summary of the build recorded for <file>
rep() { local bn; bn=$(basename "$1")
  echo "mutation: $2 killed, $3 survived, 0 timeout, $4 marked, 0 not reached, 0 not emitted" > $aux/rep/$bn.txt
  local ms="" st i
  for st in killed:$2 survived:$3 marked:$4; do
    for ((i = 0; i < ${st#*:}; i++)); do ms="$ms${ms:+, }{\"site\": {\"file\": \"$1\"}, \"status\": \"${st%%:*}\"}"; done; done
  printf '{"version": 1, "kind": "mutation", "files": [{"path": "%s", "mutants": [%s]}]}\n' "${REPPATH:-$(pwd -P)/$1}" "$ms" > $aux/rep/$bn.json; }
rep_all() { rep src/semantics/a.byn "$@"; rep src/semantics/b.byn "$@"; rep src/parser/p.byn "$@"; rep src/emitter/e.byn "$@"; rep src/emitter/cprint/cp.byn "$@"; }
# a family's group is recorded as one build named after its first recorded file
b() { PATH="$aux:$PATH" bash "$root/scripts/selfhost/mutate-batch.sh" --tasks tasks.md "$@" 2>&1 || true; }
# brc: the same, output in $aux/brc.txt, exit code in $BRC
brc() { set +e; PATH="$aux:$PATH" bash "$root/scripts/selfhost/mutate-batch.sh" --tasks tasks.md "$@" > $aux/brc.txt 2>&1; BRC=$?; set -e; }
# score <file>: the file's mutation score in the baseline (the indent=2 layout quality-baseline writes), empty for no entry
score() { awk -v k="    \"$1\": {" '$0 == k { on = 1; next } on && /^    }/ { exit } on && sub(/^ *"mutation": /, "") { sub(/,$/, ""); print }' tests/quality-baseline.json; }
# path1 <report>: the path of the report's first file (mutate-batch.sh writes it indent=2)
path1() { sed -n 's/^      "path": "\(.*\)",$/\1/p' "$1" | head -n 1; }
list=$(b --list)
all_files=$(echo "$list" | cut -d' ' -f1 | sort)
sh_files=$(for k in 1 2 3; do b --shard $k/3 --list; done | cut -d' ' -f1 | sort); sh_one=$(b --shard 1/2 --list | cut -d' ' -f1 | tr '\n' ' ')
sh_two=$(b --shard 2/2 --list | cut -d' ' -f1 | tr '\n' ' '); sh_only=$(b --shard 1/2 --files src/semantics/a.byn,src/semantics/b.byn --list | cut -d' ' -f1 | tr '\n' ' ')
A='sem/SelfhostSemanticsATests/'; B="$A|sem/SelfhostSemanticsBTests/|sem/SelfhostSemanticsCTests/"
# o <filter>: the recording's --only arguments for a `|`-joined filter
o() { echo "--only ${1//|/ --only }"; }
touch src/semantics/z.byn; mkdir src/other; echo > src/other/z.byn; badlist=$(b --list); skiplist=$(b --files src/semantics/a.byn --list); rm -r src/other src/semantics/z.byn
list_one=$(b --files src/semantics/a.byn --list)
[ -f $aux/record.txt ] && listran=1 || listran=0
# a src/driver file is routed to `bayan test --mutate src/driver` (T48c C4): its group is not run, records nothing and fails nothing
mkdir src/driver; echo > src/driver/d.byn; drvlist=$(b --files src/driver/d.byn --list); brc --files src/driver/d.byn; drv=$(cat $aux/brc.txt); drvx=$BRC
[ -f $aux/record.txt ] && drvran=1 || drvran=0; rm -r src/driver; rm -f $aux/record.txt
# fill: an empty baseline gets an entry for every file
rep_all 3 1 1; fill=$(b); rec=$(sort $aux/record.txt); fa=$(score src/semantics/a.byn); fp=$(score src/parser/p.byn)
[ -f tmp/mutate-batch/semantics/quality-1-prog.json ] && report=1 || report=0
relpath=$(path1 tmp/mutate-batch/semantics/quality-1-prog.json)
# rise: a higher score replaces a lower one, and a lower one fails
printf '{ "version": 1, "files": { "src/semantics/a.byn": { "mutation": 0.5, "coverage": null, "branches": null } } }\n' > tests/quality-baseline.json
rep_all 4 0 0; rm $aux/record.txt; rise=$(b --files src/semantics/a.byn); ra=$(score src/semantics/a.byn); rrec=$(cat $aux/record.txt)
# drop: fails naming the file, baseline unchanged (b's rise in the same run does not get written either)
printf '{ "version": 1, "files": { "src/semantics/a.byn": { "mutation": 1.0, "coverage": null, "branches": null } } }\n' > tests/quality-baseline.json
cp tests/quality-baseline.json $aux/before.json
rep src/semantics/a.byn 1 1 0; rep src/semantics/b.byn 4 0 0; set +e; PATH="$aux:$PATH" bash "$root/scripts/selfhost/mutate-batch.sh" --tasks tasks.md > $aux/drop.txt 2>&1; dropx=$?; set -e; drop=$(cat $aux/drop.txt)
cmp -s tests/quality-baseline.json $aux/before.json && dropsame=1 || dropsame=0
dropleft=$(find tmp/mutate-batch -name 'quality-[0-9]*.json' -not -path '*/rejected/*'); droprej=$(find tmp/mutate-batch -path '*/rejected/rejected-quality-[0-9]*.json' | wc -l | tr -d ' ')
# shards split files per family: emitter cp | e; semantics a, c | b; parser p | (nothing)
rep_all 2 0 0; rm $aux/record.txt; s1=$(b --shard 1/2 | grep '^== group' | cut -d' ' -f3 | tr '\n' ' '); s2=$(b --shard 2/2 | grep '^== group' | cut -d' ' -f3 | tr '\n' ' ')
[ -f tmp/mutate-batch/semantics-shard2of2/quality-1-prog.json ] && shreport=1 || shreport=0
badshard=$(b --shard 3/2)
# a failed mutant 0 names its group; the other groups still raise the baseline
cp $aux/empty.json tests/quality-baseline.json; touch $aux/rep/a.byn.mismatch; set +e; PATH="$aux:$PATH" bash "$root/scripts/selfhost/mutate-batch.sh" --tasks tasks.md > $aux/m0.txt 2>&1; m0x=$?; set -e; m0=$(cat $aux/m0.txt); rm $aux/rep/a.byn.mismatch
m0a=$(score src/semantics/a.byn); m0p=$(score src/parser/p.byn)
touch $aux/twobuilds $aux/rep/b.byn-prog2.mismatch; set +e
PATH="$aux:$PATH" bash "$root/scripts/selfhost/mutate-batch.sh" --tasks tasks.md --files src/semantics/b.byn > $aux/m0_2.txt 2>&1
m0_2x=$?; set -e; m0_2=$(cat $aux/m0_2.txt); rm -f $aux/twobuilds $aux/rep/b.byn-prog2.mismatch
fail_matches=$(find tmp/mutate-batch/semantics -name 'quality-[0-9]*.json')
fail_rej=$(find tmp/mutate-batch/semantics/rejected -name 'rejected-quality-[0-9]*.json' 2>/dev/null || true)
REPPATH=/elsewhere/p.byn rep src/parser/p.byn 1 0 0; outside=$(b --files src/parser/p.byn); rep src/parser/p.byn 1 0 0
# an imported module's path is relative to the packageRoot src/ (SelfhostLexerCaseTests' build of `import lexer`)
REPPATH=parser/nope.byn rep src/parser/p.byn 1 0 0; brc --files src/parser/p.byn; missing=$(cat $aux/brc.txt); missingx=$BRC; rep src/parser/p.byn 1 0 0
REPPATH=parser/p.byn rep src/parser/p.byn 1 0 0; pkgrel=$(b --files src/parser/p.byn); rep src/parser/p.byn 1 0 0
pkgpath=$(path1 tmp/mutate-batch/parser/quality-1-prog.json)
# MUTATE_BASELINE: the scratch baseline is raised, the repo's is not touched
cp $aux/empty.json tests/quality-baseline.json; cp $aux/empty.json $aux/scratch.json
MUTATE_BASELINE=$aux/scratch.json b --files src/parser/p.byn > /dev/null
cmp -s tests/quality-baseline.json $aux/empty.json && grep -q '"src/parser/p.byn"' $aux/scratch.json && scratch=1 || scratch=0
# one run at a time: a live lock (this shell's pid) stops the run before anything is written, a stale one is taken over
mkdir -p tmp/mutate-batch.lock; echo $$ > tmp/mutate-batch.lock/pid; rm -f $aux/record.txt; set +e
PATH="$aux:$PATH" bash "$root/scripts/selfhost/mutate-batch.sh" --tasks tasks.md --files src/parser/p.byn > $aux/lock.txt 2>&1; lockx=$?; set -e
lockout=$(cat $aux/lock.txt); [ -f $aux/record.txt ] && lockran=1 || lockran=0; [ -f tmp/mutate-batch.lock/pid ] && lockkept=1 || lockkept=0
echo 999999 > tmp/mutate-batch.lock/pid; stale=$(b --files src/parser/p.byn); [ -e tmp/mutate-batch.lock ] && released=0 || released=1
# a lock without a pid file is held while young (its holder may be between mkdir and the pid write), stale after 60 s
mkdir tmp/mutate-batch.lock; brc --files src/parser/p.byn; pidlessx=$BRC; pidlessout=$(cat $aux/brc.txt)
touch -t 200001010000 tmp/mutate-batch.lock; brc --files src/parser/p.byn; oldx=$BRC
# a baseline the check cannot read is setup (3), not a score result (1)
echo garbage > $aux/bad.json; MUTATE_BASELINE=$aux/bad.json brc --files src/parser/p.byn; crashx=$BRC
touch $aux/nomanifest; brc --files src/parser/p.byn; nomanifest=$(cat $aux/brc.txt); nomanifestx=$BRC; rm $aux/nomanifest
# 0-build manifest: clean skip diagnostic, exit 0, baseline untouched; in a multi-group run, other groups still raise the baseline
cp $aux/empty.json tests/quality-baseline.json
touch $aux/zerobuilds; brc --files src/parser/p.byn; zero=$(cat $aux/brc.txt); zerox=$BRC; rm $aux/zerobuilds
cmp -s tests/quality-baseline.json $aux/empty.json && zerosame=1 || zerosame=0
touch $aux/zerobuilds-p.byn; brc; zeromix=$(cat $aux/brc.txt); zeromixx=$BRC; rm $aux/zerobuilds-p.byn
zeromixa=$(score src/semantics/a.byn); zeromixp=$(score src/parser/p.byn)
touch $aux/testfail; brc --files src/parser/p.byn; testfail=$(cat $aux/brc.txt); testfailx=$BRC; rm $aux/testfail
touch $aux/hostcrash; brc --files src/parser/p.byn; hostcrash=$(cat $aux/brc.txt); hostcrashx=$BRC; rm $aux/hostcrash
brc --files src/parser/p.byn; tdef=$(cat $aux/mutate-timeout.txt); BAYAN_TEST_TIMEOUT_MS=4321 brc --files src/parser/p.byn; tset=$(cat $aux/mutate-timeout.txt)
jdef=$(cat $aux/mutate-args.txt); brc --files src/parser/p.byn --jobs 3; jset=$(cat $aux/mutate-args.txt); jexe=$(cat $aux/mutate-exe.txt)
brc --files src/parser/p.byn --jobs 0; j0=$(cat $aux/brc.txt); j0x=$BRC; brc --files src/parser/p.byn --jobs x; jx=$(cat $aux/brc.txt); jxx=$BRC
touch $aux/rep/p.byn.mismatch $aux/replayok; brc --files src/parser/p.byn; alone=$(cat $aux/brc.txt); alonex=$BRC; rm $aux/rep/p.byn.mismatch $aux/replayok
mv csharp/Bayan.Cli/bin/Debug/net10.0/bayan $aux/bayan; brc --files src/parser/p.byn; nocli=$(cat $aux/brc.txt); noclix=$BRC; cd "$root"
wf=$(cat .github/workflows/mutation.yml); [ -f $aux/dotnet-calls.txt ] && dotnetcalls=$(cat $aux/dotnet-calls.txt) || dotnetcalls=""
rm -rf "$r" "$aux"
fail() { echo "FAIL: $1"; echo "$2"; exit 1; }
want="src/emitter/cprint/cp.byn -> emit-c/SelfhostEmitter|emit-c/SelfhostEmitterT9Tests/
src/emitter/e.byn -> emit-c/SelfhostEmitter|emit-c/SelfhostEmitterT9Tests/
src/parser/p.byn -> parse/SelfhostParser
src/semantics/a.byn -> $B
src/semantics/b.byn -> $B
src/semantics/c.byn -> $B"
[ "$list" = "$want" ] || fail "--list mapping differs (want a, b, c: the union A|B|C sorted, glob class skipped; p: directory default; emitter/ and emitter/cprint/ one family)" "$list"
grep -q 'src/other/z.byn' <<<"$badlist" && grep -q 'no test family' <<<"$badlist" || fail "an unknown directory was not a FAIL naming it" "$badlist"
[ "$skiplist" = "src/semantics/a.byn -> $A" ] || fail "--files a.byn was stopped by a family-less file it did not choose" "$skiplist"
[ $listran = 0 ] || fail "--list recorded" ""
[ "$drvlist" = "src/driver/d.byn -> bayan test --mutate src/driver" ] || fail "a src/driver file was not routed to bayan test --mutate src/driver" "$drvlist"
[ "$drvx" = 0 ] && [ $drvran = 0 ] && grep -qxF '== group driver: skipped (no golden snapshot): src/driver/d.byn mutate under `bayan test --mutate src/driver` (spec 019 T48c C4)' <<<"$drv" || fail "the driver group ran, recorded or failed (rc=$drvx, recorded=$drvran)" "$drv"
[ "$(echo "$rec" | wc -l | tr -d ' ')" = 3 ] || fail "a family's files did not share one recording (want 3 recordings)" "$rec"
grep -qxF "src/emitter/cprint/cp.byn,src/emitter/e.byn --only emit-c/SelfhostEmitter --only emit-c/SelfhostEmitterT9Tests/" <<<"$rec" || fail "emitter/ and emitter/cprint/ were not recorded as one family" "$rec"
grep -qxF "src/semantics/a.byn,src/semantics/b.byn,src/semantics/c.byn $(o "$B")" <<<"$rec" || fail "a, b and c were not recorded together with their union filter" "$rec"
grep -q '^mutation: 3 killed, 1 survived, 0 timeout, 1 marked' <<<"$fill" || fail "bayan mutate's summary was not printed" "$fill"
[ "$fa" = 0.75 ] && [ "$fp" = 0.75 ] || fail "an empty baseline was not filled (a=$fa p=$fp)" "$fill"
[ $report = 1 ] || fail "the report was not written to tmp/mutate-batch/semantics/quality-1-prog.json" "$fill"
[ "$ra" = 1.0 ] || fail "a higher score did not replace the baseline (a=$ra)" "$rise"
[ "$rrec" = "src/semantics/a.byn $(o "$A")" ] || fail "--files a.byn did not record a with its own filter only" "$rrec"
grep -q '^baseline: mutation score of src/semantics/a.byn fell from 1.0 to 0.5 ' <<<"$drop" || fail "a drop did not name the file with old and new score" "$drop"
[ $dropx = 1 ] && [ $dropsame = 1 ] || fail "a drop exited $dropx or changed the baseline" "$drop"
[ -z "$dropleft" ] && [ "$droprej" = 3 ] || fail "a refused check left accepted reports ($dropleft) or rejected $droprej, not 3 (one per group)" "$drop"
[ "$s1" = "emitter-shard1of2 parser-shard1of2 semantics-shard1of2 " ] && [ "$s2" = "emitter-shard2of2 semantics-shard2of2 " ] || fail "--shard named the groups '$s1' / '$s2'" ""
[ "$shreport" = 1 ] || fail "a sharded group's report was not written to tmp/mutate-batch/semantics-shard2of2/" ""
[ "$sh_files" = "$all_files" ] || fail "the union of --shard 1..3/3 differs from the unsharded files (a file lost or placed twice)" "$sh_files"
[ "$sh_one" = "src/emitter/cprint/cp.byn src/parser/p.byn src/semantics/a.byn src/semantics/c.byn " ] && [ "$sh_two" = "src/emitter/e.byn src/semantics/b.byn " ] || fail "--shard i mod n split: '$sh_one' / '$sh_two'" ""
[ "$sh_only" = "src/semantics/a.byn " ] || fail "--files with --shard did not restrict after sharding ('$sh_only')" ""
[ "$list_one" = "src/semantics/a.byn -> $A" ] || fail "--files a.byn --list did not narrow the filter to a.byn's own" "$list_one"
grep -q '^group parser: report: .*quality-1-prog.json: path parser/nope.byn is no file under the repo root' <<<"$missing" || fail "a report path that is no file under the root or src/ did not fail the group" "$missing"
[ "$lockx" = 3 ] && grep -q "mutate-batch: .*tmp/mutate-batch is in use by another run (lock .*, pid $$)" <<<"$lockout" && [ $lockran = 0 ] && [ $lockkept = 1 ] || fail "a live lock did not stop the run with exit 3 (rc=$lockx, ran=$lockran, kept=$lockkept)" "$lockout"
grep -q '^== group parser' <<<"$stale" && [ $released = 1 ] || fail "a stale lock was not taken over, or the lock outlived the run (released=$released)" "$stale"
[ "$missingx" = 4 ] && [ "$nomanifestx" = 4 ] || fail "a group failing for its files exited $missingx / $nomanifestx, not 4" "$missing"
[ "$noclix" = 3 ] && [ "$crashx" = 3 ] || fail "a setup failure (no pinned bayan / unreadable baseline) exited $noclix / $crashx, not 3" "$nocli"
[ "$pidlessx" = 3 ] && [ "$oldx" = 0 ] || fail "a pid-less lock exited $pidlessx while young (want 3) and $oldx when old (want 0)" "$pidlessout"
grep -q 'want k/n' <<<"$badshard" || fail "a bad --shard was accepted" "$badshard"
[ "$m0x" = 4 ] && [ "$m0p" = 1.0 ] && [ -z "$m0a" ] || fail "a failed mutant 0 exited $m0x (a=$m0a p=$m0p)" "$m0"
grep -q '^group semantics: mutation: the recording does not replay on the unmutated build' <<<"$m0" || fail "a failed mutant 0 did not name its group" "$m0"
[ "$tdef" = 1800000 ] || fail "bayan mutate saw BAYAN_TEST_TIMEOUT_MS=$tdef with none from the caller (want 1800000)" ""
[ "$tset" = 4321 ] || fail "bayan mutate saw BAYAN_TEST_TIMEOUT_MS=$tset with 4321 from the caller" ""
[ "$alonex" = 4 ] && grep -qF "group parser: mutation: mutant 0 of $aux/bin/p.byn/prog failed under bayan mutate's limit BAYAN_TEST_TIMEOUT_MS=1800000 ms, but the unmutated replay passes when run alone (tmp/mutate-batch/parser/mutate-1-prog.txt); raise BAYAN_TEST_TIMEOUT_MS" <<<"$alone" \
  && ! grep -q 'does not replay' <<<"$alone" || fail "a mutant 0 whose replay passes alone exited $alonex (want 4) or was not noted as passing alone under the limit" "$alone"
grep -q '^group parser: mutation: the recording wrote no tmp/mutate-batch/parser/snap/manifest.json' <<<"$nomanifest" || fail "a manifest-less recording did not name its group" "$nomanifest"
[ "$zerox" = 0 ] && [ "$zerosame" = 1 ] && grep -qxF '== group parser: skipped (0 builds in manifest produced reports for src/parser/p.byn)' <<<"$zero" \
  || fail "a 0-build manifest did not skip cleanly (rc=$zerox, same=$zerosame)" "$zero"
[ "$zeromixx" = 0 ] && [ "$zeromixa" = 1.0 ] && [ -z "$zeromixp" ] && grep -qxF '== group parser: skipped (0 builds in manifest produced reports for src/parser/p.byn)' <<<"$zeromix" \
  || fail "a mixed 0-build manifest run failed or did not update other groups (rc=$zeromixx, a=$zeromixa, p=$zeromixp)" "$zeromix"
[ "$testfailx" = 4 ] && grep -qF 'group parser: mutation: recording under BAYAN_SNAPSHOT: 2 test(s) failed (tmp/mutate-batch/parser/record.txt): sem/SelfhostSemanticsDTests/format-round3; sem/SelfhostSemanticsETests/time — first: two runs differ' <<<"$testfail" || fail "failed tests in the recording exited $testfailx (want 4) or did not name both" "$testfail"
[ "$hostcrashx" = 3 ] && grep -q '^group parser: mutation: recording the tests under BAYAN_SNAPSHOT failed (tmp/mutate-batch/parser/record.txt)' <<<"$hostcrash" || fail "a recording with no failed test (host crash) exited $hostcrashx, not 3" "$hostcrash"
grep -q 'pinned-bayan: PINNED_BAYAN=.*/csharp/Bayan.Cli/bin/Debug/net10.0/bayan is not an executable' <<<"$nocli" || fail "a missing CLI did not name the pinned bayan" "$nocli"
[ "$relpath" = src/semantics/a.byn ] || fail "the copied report's path was not rewritten repo-root-relative (got $relpath)" "$fill"
grep -q '^group parser: report: .*quality-1-prog.json: path /elsewhere/p.byn is not under the repo root' <<<"$outside" || fail "a report path outside the repo root did not fail the group naming the report" "$outside"
[ "$pkgpath" = src/parser/p.byn ] || fail "a path relative to the packageRoot src/ was not resolved there (got $pkgpath)" "$pkgrel"
[ $scratch = 1 ] || fail "MUTATE_BASELINE did not take the place of tests/quality-baseline.json" ""
[ "$m0_2x" != 0 ] && [ -z "$fail_matches" ] && [ -n "$fail_rej" ] || fail "a failed group's report was matched by the merge job's glob ($fail_matches)" "$m0_2"
[ -z "$dotnetcalls" ] || fail "mutate-batch.sh called dotnet" "$dotnetcalls"
case " $jdef " in *" --jobs "*) fail "--jobs 1 (the default) passed --jobs to bayan mutate" "$jdef";; esac
case " $jset " in *" --jobs 3 -- python3 "*) ;; *) fail "--jobs 3 did not reach bayan mutate as --jobs 3" "$jset";; esac
[ "$jexe" = "$PINNED_BAYAN" ] || fail "bayan mutate under --jobs 3 did not get BAYAN_EXE naming the pinned bayan (got $jexe)" ""
[ "$j0x" = 2 ] && grep -qF "mutate-batch: --jobs expects a whole number from 1, got '0'" <<<"$j0" || fail "--jobs 0 exited $j0x (want 2) or did not name the value" "$j0"
[ "$jxx" = 2 ] && grep -qF "mutate-batch: --jobs expects a whole number from 1, got 'x'" <<<"$jx" || fail "--jobs x exited $jxx (want 2) or did not name the value" "$jx"
has() { grep -qE "$1" <<<"$wf" || fail "mutation.yml: $2" ""; }
has '^permissions:' "no workflow-level permissions"; has '^  contents: read$' "permissions are not contents: read"
[ "$(echo "$wf" | grep -c 'git fetch -q --depth=1 --no-tags "$GITHUB_SERVER_URL/$GITHUB_REPOSITORY.git" "$GITHUB_SHA"')" = 2 ] || fail "mutation.yml: both jobs need the tokenless shell checkout" ""
grep -qE 'uses: actions/checkout@' <<<"$wf" && fail "mutation.yml: actions/checkout is back (it persists a token)" ""
grep -qE 'GITHUB_TOKEN|secrets\.' <<<"$wf" && fail "mutation.yml: a token (GITHUB_TOKEN / secrets.) in the file" ""
has '^          MUTATE_FILES: \$\{\{ inputs\.files \}\}$' "the files input does not reach the Mutate step through env: MUTATE_FILES"
has '^          MUTATE_TASKS: \$\{\{ inputs\.tasks \}\}$' "the tasks input does not reach the Mutate step through env: MUTATE_TASKS (no hardcoded 010 default)"
grep 'inputs\.' <<<"$wf" | grep -vE '^          MUTATE_(FILES|TASKS): ' >/dev/null && fail "mutation.yml: \${{ inputs. outside the Mutate step's env:" ""
grep -qE "default: 'docs/specs/010-self-hosted-semantics/010-tasks\.md'" <<<"$wf" && fail "mutation.yml: tasks input default is still hardcoded to 010-tasks.md only" ""
has 'if \[ -n "\$MUTATE_TASKS" \]; then' "the run does not gate --tasks on non-empty MUTATE_TASKS"
has 'args\+=\(--tasks "\$t"\)' "the run does not pass --tasks \"\$t\" for each MUTATE_TASKS entry"
has 'args=\(--shard "\$SHARD/4" --jobs 4\)' "the dispatch run does not pass --shard \"\$SHARD/4\" --jobs 4"
has 'args=\(--shard "\$\(\(slot \* 4 \+ SHARD\)\)/16" --jobs 4\)' "the scheduled run does not use a bounded rotating /16 slice"
has 'if \[ -n "\$MUTATE_FILES" \]; then args\+=\(--files "\$MUTATE_FILES"\); fi' "--files \"\$MUTATE_FILES\" is not added only when non-empty"
has '^  schedule:' "the bounded nightly schedule is not enabled"
has '^    timeout-minutes: 240$' "mutate job does not enforce a safe <6h timeout-minutes (240)"
has '^        timeout-minutes: 210$' "Mutate step does not enforce a bounded step timeout-minutes (210)"
has '^    timeout-minutes: 30$' "merge job does not enforce timeout-minutes (30)"
has '^concurrency:' "no concurrency group"; has 'group: mutation-\$\{\{ github.ref \}\}' "the concurrency group is not mutation-\${{ github.ref }}"
has 'cancel-in-progress: false' "concurrency cancels runs in progress"
[ "$(echo "$wf" | grep -c 'name: quality-baseline-')" = 0 ] || fail "mutation.yml: a shard uploads its own tests/quality-baseline.json" ""
has '^    needs: mutate$' "no merge job needing the shard job"
has 'mapfile -t reports < <\(find reports' "the merge job collects no reports"
has 'scripts/bayan-tool.sh quality-baseline check tests/quality-baseline.json \. "\$\{reports\[@\]\}"' "the merge job does not check the reports before updating"
has 'scripts/bayan-tool.sh quality-baseline update tests/quality-baseline.json \. "\$\{reports\[@\]\}"' "the merge job runs no single update over all reports"
has 'Apply the run by `bash scripts/bayan-tool.sh quality-baseline update tests/quality-baseline\.json \. <reports\.\.\.>`' "the header does not document applying the run by updating from the reports"
has 'on a chore/ branch off current dev, never by copying the baseline file' "the header does not warn against copying the baseline file"
has 'name: accepted-reports' "the merge job does not upload the accepted reports artifact"
has 'path: reports/\*\*/quality-\[0-9\]\*\.json' "the merge job reports upload path is not the accepted reports"
echo PASS

#!/bin/bash
# land.sh on a fixture repo with a stub wave-brief and guard.sh, run by /bin/bash (3.2 on macOS): it refuses a last
# commit that is not a lone `docs(010): T99 review (PASS` commit, a branch that changes scripts/selfhost/ or edits tests/quality-baseline.json, and a branch that
# moves while it is checked, one with no merge base, and a prompt with no guard line; the fixture path holds & and ' (the guard must still run); it runs the base checkout's guard by absolute path, without --mutate/--seed,
# refuses before any merge when the base checkout's preflight.sh fails (and passes it the spec, task, branch and BAYAN_BASE), and lands a two-round reviewed branch; tests/quality-baseline.json changes only when the guard run left its coverage report
# (tmp/guard-run/coverage/bayan-quality.json, the only place the real guard writes one; no quality-*.json): a landing with
# none leaves the baseline alone, one fills coverage and branches, one with a higher coverage raises it (both in the tick commit),
# a lower line or branch coverage is refused before the merge leaving the recorded value unchanged, and a malformed report is refused before the merge. With csharp/tests/Bayan.Tests/BootstrapTests.cs on the base, a branch that changes src/ is refused before the merge when the base
# changed src/ or runtime/ after it branched (012 T6: bootstrap/ is regenerated on the branch); a regeneration with no diff lands with a `Bootstrap-unchanged: <sha>` trailer that
# scripts/ci/bootstrap-fresh.sh accepts, one with a diff commits bootstrap/ and no trailer. `--check` runs preflight and the guard only: no review, merge or tick, and the same exits.
set -e
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "$0")/../.." && pwd)"
r="$root/tmp/land&test'q"; aux="$root/tmp/land-test-aux"
rm -rf "$r" "$aux" && mkdir -p "$r/scripts/selfhost" "$r/docs/specs/010-self-hosted-semantics/reviews" "$aux" && cd "$r"
git init -q -b base
# the stub bayan (scripts/bayan-tool.sh runs $PINNED_BAYAN) stands in for wave-brief (`run <root>/tools/wave-brief.byn -- . T99 --spec 010`); any other tool runs on the real pinned bayan
cat > "$aux/bayan" <<'STUB'
#!/bin/bash
# `build … -o <out>` (stage 1) writes a stage 1 that emits the checked worktree's own bootstrap/bayan.c, so the C comes out unchanged
[ "$1 $4" = "build -o" ] && { printf '#!/bin/bash\ncat bootstrap/bayan.c\n' > "$5"; chmod +x "$5"; exit 0; }
case $2 in */wave-brief.byn) d=tmp/010-$(echo "$5" | tr A-Z a-z); mkdir -p "$d"
  if [ -n "${NOGUARD:-}" ]; then : > "$d/prompt.md"; else echo "bash scripts/selfhost/guard.sh --base x --mutate a.byn --seed 3 --filter F" > "$d/prompt.md"; fi; exit 0;; esac
exec "$REAL_BAYAN" "$@"
STUB
chmod +x "$aux/bayan"; export REAL_BAYAN=$(cd "$root" && env -u PINNED_BAYAN bash scripts/pinned-bayan.sh) PINNED_BAYAN=$aux/bayan
# the stub guard logs the path it runs as; with $AUX/move it adds a commit to feat-move, as a writer still pushing would
cat > scripts/selfhost/guard.sh <<'STUB'
echo "$0" >> "$AUX/guard-ran.txt"; echo "$*" > "$AUX/guard-args.txt"
[ -f "$AUX/covreport" ] && mkdir -p tmp/guard-run/coverage && cp "$AUX/covreport" tmp/guard-run/coverage/bayan-quality.json
[ -f "$AUX/move" ] && git branch -f feat-move "$(git commit-tree -p HEAD -m "test: unchecked" 'HEAD^{tree}')"
[ -f "$AUX/guard-fail" ] && { echo "GUARD FAIL: stub"; exit 1; }
echo GUARD PASS
STUB
# the stub preflight logs its arguments and the base it was given; with $AUX/preflight-fail it fails
printf 'echo "$* BAYAN_BASE=$BAYAN_BASE" > "$AUX/preflight-args.txt"\n[ -f "$AUX/preflight-fail" ] && { echo "FAIL cites: stub"; exit 1; }\necho "ok cites"\n' > scripts/selfhost/preflight.sh
printf '/tmp/\n' > .gitignore
printf -- '- [ ] T99 fixture\n' > docs/specs/010-self-hosted-semantics/010-tasks.md
mkdir tests; printf '{ "version": 1, "files": { "x.byn": { "mutation": 0.5, "coverage": null } } }\n' > tests/quality-baseline.json; cp tests/quality-baseline.json "$aux/baseline.json"
git add -A && git commit -qm "test: base"
export AUX=$aux
REV=docs/specs/010-self-hosted-semantics/reviews/T99.md
# review [verdict [subject]]: commit a review of HEAD
review() { mkdir -p ${REV%/*}; printf '# T99 review\nCommit: %s\nVerdict: %s\n' "$(git rev-parse HEAD)" "${1:-PASS}" > $REV; git add $REV
  git commit -qm "${2:-docs(010): T99 review (${1:-PASS}, round 1)}"; }
code() { git switch -q -c "$1" base; echo "$1" > "$1.txt"; git add -A; git commit -qm "test: code"; }
land() { /bin/bash "$root/scripts/selfhost/land.sh" T99 "$1" 2>&1 || true; }
code feat-chore; review PASS "chore(worker): T99 review (PASS, round 1)"; git switch -q base
code feat-extra; mkdir -p ${REV%/*}; printf '# T99 review\nCommit: %s\nVerdict: PASS\n' "$(git rev-parse HEAD)" > $REV; echo x >> feat-extra.txt
git add -A; git commit -qm "docs(010): T99 review (PASS, round 1)"; git switch -q base
code feat-guard; echo '# rewritten' >> scripts/selfhost/guard.sh; git commit -qam "test: guard"; review; git switch -q base
code feat-baseline; echo '{}' > tests/quality-baseline.json; git commit -qam "test: baseline"; review; git switch -q base
code feat-move; review; git switch -q base
git switch -q --orphan feat-orphan; echo o > o.txt; git add -A; git commit -qm "test: orphan"; review; git switch -q -f base
code feat-ok; review FAIL; echo fix >> feat-ok.txt; git commit -qam "test: fix"; review PASS "docs(010): T99 review (PASS, round 2)"; git switch -q base
chore=$(land feat-chore); extra=$(land feat-extra); guard=$(land feat-guard); orphan=$(land feat-orphan)
noguard=$(NOGUARD=1 land feat-ok)
touch $aux/preflight-fail; prehead=$(git rev-parse HEAD); pre=$(land feat-ok); prehead2=$(git rev-parse HEAD); rm $aux/preflight-fail
touch $aux/move; moved=$(land feat-move); rm $aux/move; moved_in=$(git log --format=%s base | grep -c unchecked || true)
# --check: preflight and the guard, no review, no merge, no tick (feat-chore has no valid review commit and still passes)
check() { /bin/bash "$root/scripts/selfhost/land.sh" --check T99 "$1" 2>&1 && echo "rc=0" || echo "rc=$?"; }
rm -f $aux/guard-ran.txt $aux/preflight-args.txt; chkhead=$(git rev-parse HEAD); chk=$(check feat-chore); chkran=$(cat $aux/guard-ran.txt 2>/dev/null || true); chkpargs=$(cat $aux/preflight-args.txt)
chkhead2=$(git rev-parse HEAD); chkticked=$(grep -c '^- \[x\] T99 ' docs/specs/010-self-hosted-semantics/010-tasks.md || true)
touch $aux/preflight-fail; chkpre=$(check feat-chore); rm $aux/preflight-fail
touch $aux/guard-fail; chkguard=$(check feat-chore); rm $aux/guard-fail
chkscope=$(check feat-guard)
rm -f $aux/guard-ran.txt; ok=$(land feat-ok); ran=$(cat $aux/guard-ran.txt 2>/dev/null || true); ticked=$(grep -c '^- \[x\] T99 ' docs/specs/010-self-hosted-semantics/010-tasks.md || true)
gargs=$(cat $aux/guard-args.txt); pargs=$(cat $aux/preflight-args.txt); cmp -s tests/quality-baseline.json $aux/baseline.json && noreport=1 || noreport=0
# further landings on top of the first (T99 unticked first, so each tick commit is not empty), the guard run leaving a coverage report
next() { code "$1"; review; git switch -q base
  if grep -q '^- \[x\] T99 ' docs/specs/010-self-hosted-semantics/010-tasks.md; then
    perl -i -pe 's/^- \[x\] T99 /- [ ] T99 /' docs/specs/010-self-hosted-semantics/010-tasks.md; git commit -qam "test: untick T99"
  fi; }
covrep() { printf '{"version": 1, "kind": "coverage", "files": [{"path": "y.byn", "lines": {"covered": %s, "total": 4, "missed": []}, "branches": {"covered": %s, "total": 2, "missed": []}}]}\n' "$1" "$2" > $aux/covreport; }
# ycov: y.byn's baseline entry as `"mutation": null, "coverage": 1.0, ...` (the indent=2 layout quality-baseline writes), empty for none
ycov() { awk '$0 == "    \"y.byn\": {" { on = 1; next } on && /^    }/ { exit } on { sub(/^ +/, ""); printf "%s%s", s, $0; s = " " }' tests/quality-baseline.json; }
next feat-fill; covrep 3 1
fill=$(land feat-fill); filled=$(ycov); intick=$(git log -1 --format=%s -- tests/quality-baseline.json)
next feat-rise; covrep 4 2; rise=$(land feat-rise); rose=$(ycov)
next feat-drop; covrep 1 2; cp tests/quality-baseline.json $aux/before-drop.json; dropbase=$(git rev-parse HEAD)
drop=$(land feat-drop); dropped=$(ycov); drophead=$(git rev-parse HEAD); droptree=$(git status --porcelain --untracked-files=no)
cmp -s tests/quality-baseline.json $aux/before-drop.json && dropsame=1 || dropsame=0
next feat-brdrop; covrep 4 1; brbase=$(git rev-parse HEAD)
brdrop=$(land feat-brdrop); brhead=$(git rev-parse HEAD); brtree=$(git status --porcelain --untracked-files=no)
cmp -s tests/quality-baseline.json $aux/before-drop.json && brsame=1 || brsame=0
next feat-bad; echo '{' > $aux/covreport; badbase=$(git rev-parse HEAD)
bad=$(land feat-bad); badhead=$(git rev-parse HEAD); badtree=$(git status --porcelain --untracked-files=no)
cmp -s tests/quality-baseline.json $aux/before-drop.json && badsame=1 || badsame=0
rm -f $aux/covreport; mkdir -p csharp/tests/Bayan.Tests src; echo t > csharp/tests/Bayan.Tests/BootstrapTests.cs; echo a > src/a.byn; git add -A; git commit -qm "test: bootstrap tests"
code feat-stale; echo b > src/a.byn; git commit -qam "test: selfhost"; review; git switch -q base
echo c > src/c.byn; git add -A; git commit -qm "test: base selfhost"; stalehead=$(git rev-parse HEAD); stale=$(land feat-stale); stalehead2=$(git rev-parse HEAD)
# a src/ change whose regeneration leaves bootstrap/ unchanged lands with a Bootstrap-unchanged trailer that scripts/ci/bootstrap-fresh.sh
# accepts; one that also changes the runtime commits the new bootstrap/ copy and no trailer
mkdir -p bootstrap runtime; for f in bayan-rt.h bayan-rt.c; do echo "$f" > runtime/$f; cp runtime/$f bootstrap/$f; done; echo c > bootstrap/bayan.c
git add -A; git commit -qm "test: bootstrap seed"; seedhead=$(git rev-parse HEAD)
regen() { git switch -q -c "$1" base; shift; for f in "$@"; do echo "$1" >> "$f"; done; git add -A; git commit -qm "test: selfhost"; review; git switch -q base; }
regen feat-same src/a.byn; samesha=$(git rev-parse --short=9 feat-same); same=$(land feat-same); samemsg=$(git log -1 --format=%B)
samefresh=$(bash "$root/scripts/ci/bootstrap-fresh.sh" "$seedhead" HEAD 2>&1 && echo rc=0 || echo rc=$?)
perl -i -pe 's/^- \[x\] T99 /- [ ] T99 /' docs/specs/010-self-hosted-semantics/010-tasks.md; git commit -qam "test: untick T99"
regen feat-rt src/a.byn runtime/bayan-rt.c; rt=$(land feat-rt); rtmsg=$(git log -1 --format=%B); rtfiles=$(git diff --name-only HEAD^ HEAD -- bootstrap/)
rm -f $aux/covreport; baseline=$(land feat-baseline)  # last: if it were accepted, its merge must not break the cases above
cd "$root"; rm -rf "$r" "$aux"
fail() { echo "FAIL: $1"; echo "$2"; exit 1; }
grep -q "LAND REFUSED: the branch's last commit must" <<<"$chore" || fail "a chore(worker) review commit was accepted" "$chore"
grep -q "LAND REFUSED: the branch's last commit must" <<<"$extra" || fail "a review commit touching another file was accepted" "$extra"
grep -q 'LAND REFUSED: feat-guard changes scripts/selfhost/' <<<"$guard" || fail "a branch that changes scripts/selfhost/ was accepted" "$guard"
grep -q 'LAND REFUSED: feat-baseline edits tests/quality-baseline.json; only land.sh and the batch mutation run write it' <<<"$baseline" || fail "a branch that edits tests/quality-baseline.json was accepted" "$baseline"
grep -q 'LAND REFUSED: cannot diff feat-orphan' <<<"$orphan" || fail "a branch with no merge base was not refused" "$orphan"
grep -q "LAND REFUSED: tmp/010-t99/prompt.md has no line starting 'bash scripts/selfhost/guard.sh'" <<<"$noguard" || fail "a prompt with no guard line did not refuse with a message" "$noguard"
grep -q '^FAIL cites: stub$' <<<"$pre" && grep -q '^LAND REFUSED: preflight failed' <<<"$pre" && [ "$prehead" = "$prehead2" ] || fail "a failing preflight did not refuse before the merge" "$pre"
[ "$pargs" = "010 T99 feat-ok BAYAN_BASE=base" ] || fail "preflight ran with '$pargs', not the spec, task, branch and base" "$ok"
grep -q '^CHECK OK T99$' <<<"$chk" && grep -q '^rc=0$' <<<"$chk" && [ "$chkran" = "$r/scripts/selfhost/guard.sh" ] && [ "$chkpargs" = "010 T99 feat-chore BAYAN_BASE=base" ] && [ "$chkhead" = "$chkhead2" ] && [ "$chkticked" = 0 ] \
  || fail "--check did not run preflight and the guard alone (ticked: $chkticked)" "$chk"
grep -q '^LAND REFUSED: preflight failed' <<<"$chkpre" && grep -q '^rc=1$' <<<"$chkpre" || fail "--check did not exit 1 on a failing preflight" "$chkpre"
grep -q '^LAND REFUSED: guard failed' <<<"$chkguard" && grep -q '^rc=1$' <<<"$chkguard" || fail "--check did not exit 1 on a failing guard" "$chkguard"
grep -q 'LAND REFUSED: feat-guard changes scripts/selfhost/' <<<"$chkscope" && grep -q '^rc=1$' <<<"$chkscope" || fail "--check accepted a branch that changes scripts/selfhost/" "$chkscope"
grep -q 'LAND REFUSED: feat-move moved' <<<"$moved" || fail "a branch that moved during the guard was not refused" "$moved"
[ "$moved_in" = 0 ] || fail "the commit added during the guard was merged unchecked" "$moved"
grep -q '^LANDED T99$' <<<"$ok" || fail "a well-reviewed branch did not land under /bin/bash" "$ok"
[ "$ticked" = 1 ] || fail "the task was not ticked" "$ok"
[ "$ran" = "$r/scripts/selfhost/guard.sh" ] || fail "the guard ran as '$ran', not the base checkout's by absolute path" "$ok"
[ "$gargs" = "--base base --filter F" ] || fail "the guard ran with '$gargs', not without --mutate and --seed" "$ok"
grep -q "LAND REFUSED: base changed src/ or runtime/ after feat-stale branched" <<<"$stale" && [ "$stalehead" = "$stalehead2" ] || fail "a src/ branch landed after the base changed src/ (bootstrap/ would not match the merged tree)" "$stale"
grep -q '^LANDED T99$' <<<"$same" && grep -qx "Bootstrap-unchanged: $samesha" <<<"$samemsg" || fail "an unchanged regeneration did not land with its trailer (message: $samemsg)" "$same"
[ "$samefresh" = rc=0 ] || fail "bootstrap-fresh.sh refused the trailer land.sh wrote" "$samefresh"
grep -q '^LANDED T99$' <<<"$rt" && ! grep -q Bootstrap-unchanged <<<"$rtmsg" && [ "$rtfiles" = bootstrap/bayan-rt.c ] \
  || fail "a regeneration with a diff did not commit bootstrap/ without a trailer (bootstrap/ files: $rtfiles; message: $rtmsg)" "$rt"
[ $noreport = 1 ] || fail "a landing without a coverage report changed tests/quality-baseline.json" "$ok"
grep -q '^LANDED T99$' <<<"$fill" && [ "$filled" = '"mutation": null, "coverage": 0.75, "branches": 0.5' ] || fail "a landing with a coverage report did not fill coverage and branches (y.byn: $filled)" "$fill"
[ "$intick" = "chore(010): tick T99" ] || fail "the baseline change is not in the tick commit (last commit touching it: $intick)" "$fill"
grep -q '^LANDED T99$' <<<"$rise" && [ "$rose" = '"mutation": null, "coverage": 1.0, "branches": 1.0' ] || fail "a landing with a higher coverage did not raise the baseline (y.byn: $rose)" "$rise"
grep -q '^baseline: coverage score of y.byn fell from 1.0 to 0.25 ' <<<"$drop" && grep -q '^LAND REFUSED: coverage dropped below tests/quality-baseline.json' <<<"$drop" && [ "$drophead" = "$dropbase" ] && [ -z "$droptree" ] && [ "$dropped" = '"mutation": null, "coverage": 1.0, "branches": 1.0' ] && [ $dropsame = 1 ] \
  || fail "a line coverage drop was not refused before the merge (y.byn: $dropped; head moved: $([ "$drophead" = "$dropbase" ] && echo no || echo yes))" "$drop"
grep -q '^baseline: branches score of y.byn fell from 1.0 to 0.5 ' <<<"$brdrop" && grep -q '^LAND REFUSED: coverage dropped below tests/quality-baseline.json' <<<"$brdrop" && [ "$brhead" = "$brbase" ] && [ -z "$brtree" ] && [ $brsame = 1 ] \
  || fail "a branch coverage drop was not refused before the merge (head moved: $([ "$brhead" = "$brbase" ] && echo no || echo yes))" "$brdrop"
grep -q '^LAND REFUSED: quality-baseline failed on ' <<<"$bad" && [ "$badhead" = "$badbase" ] && [ -z "$badtree" ] && [ $badsame = 1 ] \
  || fail "a malformed coverage report was not refused before the merge (head moved: $([ "$badhead" = "$badbase" ] && echo no || echo yes); dirty: $badtree)" "$bad"
echo PASS

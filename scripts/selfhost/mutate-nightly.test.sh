#!/bin/bash
# mutate-nightly.sh with a stub mutate-batch.sh (MUTATE_BATCH) in a scratch repo: a first night runs the queue once in path
# order and leaves the cursor on the last file, a failing file is logged and the next one runs; the next night wraps to the first
# file and stops before the next one once the slowest file time no longer fits before the deadline, keeping the cursor; the night
# after resumes after it; reports land in <state>/reports/<slug>/; the repo's files outside the ignored tmp/ stay unchanged (the
# stub writes the baseline it is given; the stand-in for an empty `git status --porcelain`, with no git repo to set up);
# a bad --deadline and a run outside a repo root are setup errors (exit 2); every build's score line is logged; the slowest time is
# the largest per-file last time (an outlier is replaced when its file runs again); a setup-class rc (not 0 or 1) stops the night
# without moving the cursor; a recording with failed tests skips the rest of its family that night and records no time; the failed file and the skipped ones
# go to <state>/retry and run first the next night (a night with the failure still there keeps them, one without empties it), and the
# night's skipped families persist in <state>/skip, so a restart of the same night does not record the family again; a live lock on the state or on tmp/mutate-batch stops it (exit 2), a stale lock is taken over.
set -e
root="$(cd "$(dirname "$0")/../.." && pwd)"
t="$root/tmp/mutate-nightly-test"; repo="$t/repo"; state="$t/state"
rm -rf "$t" && mkdir -p "$repo/tests" "$t/aux" && cd "$repo"
printf '{ "version": 1, "files": {} }\n' > tests/quality-baseline.json; printf 'tmp/\n' > .gitignore
tree() { find . -path ./tmp -prune -o -type f -print | LC_ALL=C sort | xargs shasum; }
clean=$(tree)
cat > "$t/aux/batch.sh" <<'STUB'
#!/bin/bash
if [ "$1" = --list ]; then printf 'src/b/z.byn -> G\nsrc/a/x.byn -> F\nsrc/a/y.byn -> F\n'; exit 0; fi
f=""; jobs=""
while [ $# -gt 0 ]; do case "$1" in
  --files) f=$2; shift 2;; --jobs) jobs=$2; shift 2;; *) shift;; esac; done
echo "$f" >> "$AUX/ran.txt"
echo "$jobs" >> "$AUX/jobs.txt"
echo '{}' >> "${MUTATE_BASELINE:-tests/quality-baseline.json}"
mkdir -p tmp/mutate-batch/g; echo "{\"file\": \"$f\"}" > tmp/mutate-batch/g/quality-1-prog.json
echo "mutation: 3 of 4 killed"
[ -f "$AUX/two" ] && echo "mutation: 1 of 2 killed"
[ -f "$AUX/setup" ] && exit 3
[ -f "$AUX/group" ] && exit 4
[ -f "$AUX/recfail" ] && [ "$f" != src/b/z.byn ] && { echo "group a: mutation: recording under BAYAN_SNAPSHOT: 1 test(s) failed (tmp/mutate-batch/a/record.txt): T.X — first: differs"; exit 4; }
case ",$f," in *,src/a/y.byn,*) exit 1;; esac
exit 0
STUB
export AUX="$t/aux" MUTATE_BATCH="$t/aux/batch.sh"
deadline=$(python3 -I -c 'import datetime; print((datetime.datetime.now() - datetime.timedelta(minutes=1)).strftime("%H:%M"))')  # ~24h ahead
night() { bash "$root/scripts/selfhost/mutate-nightly.sh" --deadline "$deadline" --state "$state" > "$t/out.txt" 2>&1; }
fail() { echo "FAIL $1"; exit 1; }
log() { cat "$state"/*.log; }

night || fail "night 1 exited $?: $(cat "$t/out.txt")"
[ "$(wc -l < "$t/aux/ran.txt" | tr -d ' ')" = 2 ] || fail "night 1 expected 2 batched calls, got $(wc -l < "$t/aux/ran.txt")"
[ "$(paste -sd';' "$t/aux/ran.txt")" = "src/a/x.byn,src/a/y.byn;src/b/z.byn" ] || fail "night 1 ran $(paste -sd';' "$t/aux/ran.txt")"
[ "$(paste -sd, "$t/aux/jobs.txt")" = 4,4 ] || fail "night 1 jobs $(paste -sd, "$t/aux/jobs.txt")"
[ "$(cat "$state/cursor")" = src/b/z.byn ] || fail "night 1 cursor $(cat "$state/cursor")"
log | grep -q '^src/a/x.byn,src/a/y.byn rc=1 secs=[0-9]* mutation: 3 of 4 killed$' || fail "night 1 log lacks the failing family batch: $(log)"
log | grep -q '^src/b/z.byn rc=0 secs=[0-9]* mutation: 3 of 4 killed$' || fail "night 1 log lacks the family after the failing one: $(log)"
log | grep -q 'stop: the queue of 3 files ran once' || fail "night 1 log lacks the full-pass stop: $(log)"
grep -q 'src/a/x.byn,src/a/y.byn' "$state/reports/src-a/quality-1-prog.json" || fail "no report in reports/src-a/"
[ "$(tree)" = "$clean" ] || fail "the repo is not clean: $(diff <(echo "$clean") <(tree))"

# night 2: the slowest per-family time (86400s, 24h) does not fit: nothing runs, the cursor stays
: > "$t/aux/ran.txt"; echo 86400 > "$state/secs/src-b"
night || fail "night 2 exited $?: $(cat "$t/out.txt")"
[ ! -s "$t/aux/ran.txt" ] || fail "night 2 (slowest 86400s) ran $(paste -sd';' "$t/aux/ran.txt")"
[ "$(cat "$state/cursor")" = src/b/z.byn ] || fail "night 2 cursor $(cat "$state/cursor")"
log | grep -q 'stop: [0-9]*s left before .*, slowest file 86400s' || fail "night 2 log lacks the deadline stop: $(log)"

# night 3: an outlier (80000s of 86340s left fits) is replaced when its family runs again, MUTATE_JOBS is forwarded, and every build's score is logged
: > "$t/aux/ran.txt"; : > "$t/aux/jobs.txt"; echo 80000 > "$state/secs/src-a"; echo 1 > "$state/secs/src-b"; touch "$t/aux/two"
MUTATE_JOBS=2 night || fail "night 3 exited $?: $(cat "$t/out.txt")"
[ "$(paste -sd';' "$t/aux/ran.txt")" = "src/a/x.byn,src/a/y.byn;src/b/z.byn" ] || fail "night 3 (wrap after the cursor) ran $(paste -sd';' "$t/aux/ran.txt")"
[ "$(paste -sd, "$t/aux/jobs.txt")" = 2,2 ] || fail "night 3 jobs $(paste -sd, "$t/aux/jobs.txt")"
[ "$(cat "$state/secs/src-a")" -lt 80000 ] || fail "night 3: the outlier time of src-a was kept ($(cat "$state/secs/src-a"))"
log | grep -q '^src/a/x.byn,src/a/y.byn rc=1 secs=[0-9]* mutation: 3 of 4 killed | mutation: 1 of 2 killed$' || fail "night 3 log lacks both builds' scores: $(log)"
rm "$t/aux/two"
[ "$(tree)" = "$clean" ] || fail "the repo is not clean after night 3: $(diff <(echo "$clean") <(tree))"

# night 4: no time recorded: 900s default
: > "$t/aux/ran.txt"; rm "$state"/secs/*
deadline=$(python3 -I -c 'import datetime; print((datetime.datetime.now() + datetime.timedelta(minutes=10)).strftime("%H:%M"))')
night || fail "night 4 exited $?: $(cat "$t/out.txt")"
[ ! -s "$t/aux/ran.txt" ] || fail "night 4 (10 min left, no family timed yet) ran $(paste -sd';' "$t/aux/ran.txt")"
log | grep -q 'stop: [0-9]*s left before .*, slowest file 900s' || fail "night 4 log lacks the 15 min default stop: $(log)"

# night 5: a setup-class rc stops the night, the cursor stays on z
: > "$t/aux/ran.txt"; touch "$t/aux/setup"
deadline=$(python3 -I -c 'import datetime; print((datetime.datetime.now() - datetime.timedelta(minutes=1)).strftime("%H:%M"))')
rc=0; night || rc=$?
[ $rc = 2 ] || fail "night 5 (setup rc 3) exited $rc, not 2"
[ "$(paste -sd';' "$t/aux/ran.txt")" = "src/a/x.byn,src/a/y.byn" ] || fail "night 5 ran $(paste -sd';' "$t/aux/ran.txt")"
[ "$(cat "$state/cursor")" = src/b/z.byn ] || fail "night 5 moved the cursor to $(cat "$state/cursor")"
log | grep -q 'stop: setup failure (rc=3) on src/a/x.byn,src/a/y.byn, cursor not moved' || fail "night 5 log lacks the setup failure: $(log)"
rm "$t/aux/setup"

# night 6: rc 4 (the family's own group failed) is logged and the cursor passes the family, every night
: > "$t/aux/ran.txt"; touch "$t/aux/group"; echo src/b/z.byn > "$state/cursor"
night || fail "night 6 (group failures) exited $?: $(cat "$t/out.txt")"
[ "$(paste -sd';' "$t/aux/ran.txt")" = "src/a/x.byn,src/a/y.byn;src/b/z.byn" ] || fail "night 6 stopped on a failing group: ran $(paste -sd';' "$t/aux/ran.txt")"
log | grep -q '^src/a/x.byn,src/a/y.byn rc=4 ' || fail "night 6 log lacks the rc=4 line: $(log)"
[ "$(cat "$state/cursor")" = src/b/z.byn ] || fail "night 6 cursor $(cat "$state/cursor")"
rm "$t/aux/group"

# night 7: a recording with failed tests (rc 4) records no time and adds all files in the batch to retry; the other family runs
: > "$t/aux/ran.txt"; touch "$t/aux/recfail"; rm -f "$state"/secs/*; echo src/b/z.byn > "$state/cursor"
night || fail "night 7 (recording failure) exited $?: $(cat "$t/out.txt")"
[ "$(paste -sd';' "$t/aux/ran.txt")" = "src/a/x.byn,src/a/y.byn;src/b/z.byn" ] || fail "night 7 ran $(paste -sd';' "$t/aux/ran.txt")"
log | grep -q 'skip: the tests of src/a fail under BAYAN_SNAPSHOT, .*1 test(s) failed .*T.X' || fail "night 7 log lacks the failed tests: $(log)"
[ ! -e "$state/secs/src-a" ] && [ -e "$state/secs/src-b" ] || fail "night 7: a failed recording's time was kept, or src-b's was not"
[ "$(cat "$state/cursor")" = src/b/z.byn ] || fail "night 7 cursor $(cat "$state/cursor")"
[ "$(paste -sd, "$state/retry")" = src/a/x.byn,src/a/y.byn ] || fail "night 7 retry is $(paste -sd, "$state/retry")"

# night 7b: a restart of the same night (same deadline) loads the skip set: x and y are logged rc=skip, the batch is not called for them
: > "$t/aux/ran.txt"
night || fail "night 7b exited $?: $(cat "$t/out.txt")"
[ "$(paste -sd';' "$t/aux/ran.txt")" = src/b/z.byn ] || fail "night 7b ran $(paste -sd';' "$t/aux/ran.txt"), not z only"
[ "$(log | grep -c '^src/a/x.byn rc=skip ')" = 1 ] || fail "night 7b log lacks x's rc=skip: $(log)"
[ "$(log | grep -c '^src/a/y.byn rc=skip ')" = 1 ] || fail "night 7b log lacks y's rc=skip: $(log)"

# night 7c: another night with the failure still there: the retry family batch runs first, fails again and stays in retry
: > "$t/aux/ran.txt"; rm "$state/skip"
night || fail "night 7c exited $?: $(cat "$t/out.txt")"
[ "$(paste -sd';' "$t/aux/ran.txt")" = "src/a/x.byn,src/a/y.byn;src/b/z.byn" ] || fail "night 7c ran $(paste -sd';' "$t/aux/ran.txt")"
[ "$(paste -sd, "$state/retry")" = src/a/x.byn,src/a/y.byn ] || fail "night 7c retry is $(paste -sd, "$state/retry")"

# night 7d: the failure is gone: x and y run first (batched in path order), then the rest after the cursor; retry ends empty
: > "$t/aux/ran.txt"; rm "$state/skip" "$t/aux/recfail"
night || fail "night 7d exited $?: $(cat "$t/out.txt")"
[ "$(paste -sd';' "$t/aux/ran.txt")" = "src/a/x.byn,src/a/y.byn;src/b/z.byn" ] || fail "night 7d ran $(paste -sd';' "$t/aux/ran.txt")"
[ ! -s "$state/retry" ] || fail "night 7d retry is $(paste -sd, "$state/retry")"

# night 7e: family-skip runs BEFORE the deadline check: skipped family files log rc=skip even when left < slowest,
# and only the next non-skipped family stops at the deadline without running
: > "$t/aux/ran.txt"; : > "$state"/*.log
echo src/b/z.byn > "$state/cursor"
echo 86400 > "$state/secs/src-b"
end_epoch=$(python3 -I -c '
import datetime, sys
h, m = map(int, sys.argv[1].split(":"))
now = datetime.datetime.now()
end = now.replace(hour=h, minute=m, second=0, microsecond=0)
print(int((end + datetime.timedelta(days=1) if end <= now else end).timestamp()))' "$deadline")
printf '%s\nsrc/a\n' "$end_epoch" > "$state/skip"
night || fail "night 7e exited $?: $(cat "$t/out.txt")"
[ ! -s "$t/aux/ran.txt" ] || fail "night 7e ran $(paste -sd';' "$t/aux/ran.txt") despite tight deadline"
log | grep -q '^src/a/x.byn rc=skip secs=0 no score: the recording of src/a failed earlier tonight$' || fail "night 7e did not skip x before deadline: $(log)"
log | grep -q '^src/a/y.byn rc=skip secs=0 no score: the recording of src/a failed earlier tonight$' || fail "night 7e did not skip y before deadline: $(log)"
log | grep -q 'stop: [0-9]*s left before .*, slowest file 86400s' || fail "night 7e did not stop at deadline on non-skipped z: $(log)"
[ "$(cat "$state/cursor")" = src/a/y.byn ] || fail "night 7e cursor $(cat "$state/cursor"), want src/a/y.byn"
rm "$state/skip" "$state/retry" "$state/secs/src-b"

# a live lock on the state, a live mutate-batch.sh lock on tmp/mutate-batch, a stale lock taken over
: > "$t/aux/ran.txt"; sleep 60 & holder=$!
mkdir "$state/lock"; echo $holder > "$state/lock/pid"
rc=0; night || rc=$?
[ $rc = 2 ] && grep -q 'in use by another nightly' "$t/out.txt" || fail "a live state lock did not stop the nightly with exit 2 (rc=$rc): $(cat "$t/out.txt")"
[ ! -s "$t/aux/ran.txt" ] || fail "a live state lock still ran $(paste -sd, "$t/aux/ran.txt")"
rm -r "$state/lock"; mkdir -p tmp/mutate-batch.lock; echo $holder > tmp/mutate-batch.lock/pid
rc=0; night || rc=$?
[ $rc = 2 ] && [ ! -s "$t/aux/ran.txt" ] && log | grep -q 'stop: mutate-batch.sh (pid [0-9]*) holds tmp/mutate-batch' || fail "a live batch lock did not stop the nightly (rc=$rc): $(log)"
kill $holder; wait $holder 2>/dev/null || true
mkdir "$state/lock"; echo $holder > "$state/lock/pid"; rm -r tmp/mutate-batch.lock
night || fail "a stale state lock stopped the nightly: $(cat "$t/out.txt")"
[ -s "$t/aux/ran.txt" ] && [ ! -e "$state/lock" ] || fail "a stale lock was not taken over, or the lock outlived the run"
# a lock without a pid file: held while young, stale once older than 60 s
: > "$t/aux/ran.txt"; mkdir "$state/lock"
rc=0; night || rc=$?
[ $rc = 2 ] && [ ! -s "$t/aux/ran.txt" ] || fail "a young pid-less lock did not stop the nightly (rc=$rc)"
touch -t 200001010000 "$state/lock"
night || fail "an old pid-less lock stopped the nightly: $(cat "$t/out.txt")"
[ -s "$t/aux/ran.txt" ] || fail "an old pid-less lock was not taken over"

set +e
bash "$root/scripts/selfhost/mutate-nightly.sh" --deadline 25:00 --state "$state" > "$t/out.txt" 2>&1; [ $? = 2 ] || fail "a bad --deadline did not exit 2"
(cd "$t" && bash "$root/scripts/selfhost/mutate-nightly.sh" --deadline "$deadline" --state "$state" > "$t/out.txt" 2>&1); [ $? = 2 ] || fail "a run outside a repo root did not exit 2"
echo PASS

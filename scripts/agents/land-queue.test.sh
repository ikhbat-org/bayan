#!/usr/bin/env bash
# Tests scripts/agents/land-queue.sh, land-branch.sh and resolve-rtver.sh in a scratch repo with a stub
# scripts/hosts/run.sh: order, one runner (a second refuses), a failed entry does not block the next, the reasons
# (CONFLICT, DISK FLOOR, HOST UNREACHABLE), transient retries (transport, memory, index.lock, push), stale heartbeat and long entry detection, drop/retry, runtime-version resolution.
set -u  # no pipefail: the checks pipe into grep -q
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
root="$(cd "$(dirname "$0")/../.." && pwd)"
lq="$root/scripts/agents/land-queue.sh" rv="$root/scripts/agents/resolve-rtver.sh"
t="$(mktemp -d)"; bg=""
trap '[ -n "$bg" ] && kill $bg 2> /dev/null; rm -rf "$t"' EXIT
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1 GIT_CEILING_DIRECTORIES="$t"
nfail=0; npass=0
ok() { npass=$((npass + 1)); }
bad() { echo "FAIL $1"; nfail=$((nfail + 1)); }
check() { if eval "$2"; then ok; else bad "$1"; fi; }

# --- the scratch repo: main checkout on dev, a bare origin, a stub run.sh
mkdir -p "$t/stub" "$t/wts"
git init -q --bare "$t/origin.git"
git init -q -b dev "$t/main"; cd "$t/main" || exit 1
mkdir -p runtime/tests src tests/cases/run docs
printf 'tmp/\n' > .gitignore
printf '#ifndef X\n#define BYN_RUNTIME_VERSION 4\n#endif\n' > runtime/bayan-rt.h
printf 'rows {\n    {4, 1u}, /* four */\n};\n' > runtime/tests/runtime-version.c
printf '# Changelog\n\n- base\n' > CHANGELOG.md
printf '// one comment line\n' > src/x.txt
printf 'base\n' > tests/cases/run/a.stdout
git add -A; git commit -qm base; git remote add origin "$t/origin.git"; git push -q origin dev
cat > "$t/stub/run.sh" <<'EOF'
#!/usr/bin/env bash
step=""; wt=""; msg=""; host=""
while [ $# -gt 0 ]; do
  case "$1" in
    (--worktree) wt=$2; shift 2 ;; (--commit) msg=$2; shift 2 ;; (--host) host=$2; shift 2 ;; (--clone|--jobs) shift 2 ;; (--update) shift ;;
    (*) step=$1; break ;;
  esac
done
echo "$step" >> "$STUB_LOG"
echo "start $step $host" >> "$STUB_LOG.h"
if [ "$step" = leakshapes ]; then shift; echo "$*" >> "$STUB_LOG.lsargs"; fi
trap 'echo "end $step $host" >> "$STUB_LOG.h"' EXIT
case "$step" in (golden|leakshapes) sleep "${STUB_SLEEP:-0}" ;; esac
if [ "$step" = prune ]; then
  echo "in-clone: prune: deleted: old-clone 1024 MB"
  echo "in-clone: prune: total: 1 clones, 1024 MB"
  echo "result prune rc=0 0s"
  exit 0
fi
# STUB_FAILS "<step>:<net|mem>:<n> ...": the step's first n runs fail on the transport (ssh 255) or the memory env-check
for f in ${STUB_FAILS:-}; do
  IFS=: read -r fs fk fn <<<"$f"
  [ "$fs" = "$step" ] || continue
  c=$(cat "$STUB_LOG.$step" 2> /dev/null || echo 0); echo $((c + 1)) > "$STUB_LOG.$step"
  [ "$c" -lt "$fn" ] || continue
  case "$fk" in
    (net) echo "ssh: connect to host wp1 port 22: Connection reset by peer"; echo "run.sh: no result line from wp1 (transport rc=255)" >&2; exit 2 ;;
    (fail) echo "failed run/x"; echo "result $step rc=1 5s"; exit 1 ;;
    (mem) echo "env-check: memory: 1 GB available, the run needs 6 GB"; echo "result $step rc=2 0s"; exit 2 ;;
  esac
done
case "${STUB_MODE:-ok}" in
  (suitefail) [ "$step" = suite ] && [ "$3" = docs ] && { echo "docs-check: 1 broken link"; echo "result $step rc=1 3s"; exit 1; } ;;
  (disk) echo "env-check: disk: 3 GB free under /home/t, the floor is 20 GB"; echo "result $step rc=2 0s"; exit 2 ;;
  (leaks) [ "$step" = leakshapes ] && { echo "leak-shapes: golden 9 passed, 0 failed; no runtime tests; leaking 1 keys, 64 bytes; over ratchet 1"; echo "result $step rc=3 9s"; exit 3; } ;;
esac
[ "$step" = golden ] && printf 'updated\n' > "$wt/tests/cases/run/a.stdout"
[ "$step" = regen ] && git -C "$wt" -c core.hooksPath=/dev/null commit -q --allow-empty -m "$msg"
echo "result $step rc=0 1s"
EOF
# one entry at a time unless a test turns the merge train on
export LANDQ_RUN_SH="$t/stub/run.sh" STUB_LOG="$t/stub.log" LANDQ_HEARTBEAT=1 LANDQ_TRAIN=0
# worker <id> <file> <content>: a branch from dev's tip, in its own worktree, with one commit
worker() {
  git -C "$t/main" worktree add -q -b "worker/$1" "$t/wts/$1" dev
  (cd "$t/wts/$1" && mkdir -p "$(dirname "$2")" && printf '%s\n' "$3" > "$2" && git add -A && git commit -qm "feat: $1")
}
dev_commit() { (cd "$t/main" && printf '%s\n' "$2" > "$1" && git add -A && git commit -qm "dev: $1"); }
Q="$t/main/.git/bayan-land-queue"
resw() { awk -F'\t' -v w="$1" '$3 == w { print $4 "|" $5 }' "$Q/results.tsv" | tail -1; }
res() { awk -F'\t' -v id="$1" '$2 == id { print $4 "|" $5 "|" $6 }' "$Q/results.tsv" | tail -1; }

# --- resolve-rtver: both sides took 5 -> the branch is renumbered to a fresh 6, dev's row first
worker r runtime/bayan-rt.h '#ifndef X
#define BYN_RUNTIME_VERSION 5
#endif'
(cd "$t/wts/r" && printf 'rows {\n    {4, 1u}, /* four */\n    {5, 2u}, /* r */\n};\n' > runtime/tests/runtime-version.c && git commit -qam "r rows")
git -C "$t/main" branch -q tmp-dev5 dev
git -C "$t/main" worktree add -q "$t/wts/dev5" tmp-dev5
(cd "$t/wts/dev5" && printf '#ifndef X\n#define BYN_RUNTIME_VERSION 5\n#endif\n' > runtime/bayan-rt.h \
  && printf 'rows {\n    {4, 1u}, /* four */\n    {5, 3u}, /* dev */\n};\n' > runtime/tests/runtime-version.c && git commit -qam "dev 5")
(cd "$t/wts/r" && git -c rerere.enabled=false merge -q tmp-dev5 > /dev/null 2>&1)
out=$(bash "$rv" "$t/wts/r" r 2>&1); rc=$?
check "rtver resolves (rc $rc: $out)" '[ $rc -eq 0 ]'
check "rtver takes a fresh number above both" 'grep -qx "#define BYN_RUNTIME_VERSION 6" "$t/wts/r/runtime/bayan-rt.h"'
check "rtver leaves no markers" '! grep -q "^[<=>|]\{7\}" "$t/wts/r/runtime/bayan-rt.h" "$t/wts/r/runtime/tests/runtime-version.c"'
want=$(printf '    {5, 3u}, /* dev */\n    {6, 2u}, /* r */')
check "rtver rows: dev's row, then the branch's renumbered" '[ "$(sed -n 3,4p "$t/wts/r/runtime/tests/runtime-version.c")" = "$want" ]'
check "rtver keeps the header's other lines" '[ "$(sed -n 1p "$t/wts/r/runtime/bayan-rt.h")" = "#ifndef X" ] && [ "$(sed -n 3p "$t/wts/r/runtime/bayan-rt.h")" = "#endif" ]'
(cd "$t/wts/r" && git merge --abort && git reset -q --hard)
# the branch's number above dev's is kept
(cd "$t/wts/r" && sed -i.bak 's/VERSION 5/VERSION 9/; s/{5, 2u}/{9, 2u}/' runtime/bayan-rt.h runtime/tests/runtime-version.c && rm -f runtime/*.bak runtime/tests/*.bak \
  && git commit -qam "r 9" && git -c rerere.enabled=false merge -q tmp-dev5 > /dev/null 2>&1)
out=$(bash "$rv" "$t/wts/r" r 2>&1)
check "rtver keeps a branch number above dev's ($out)" 'grep -qx "#define BYN_RUNTIME_VERSION 9" "$t/wts/r/runtime/bayan-rt.h" && grep -q "{9, 2u}" "$t/wts/r/runtime/tests/runtime-version.c"'
(cd "$t/wts/r" && git merge --abort && git reset -q --hard)
# a header conflict that is more than the version is refused
(cd "$t/wts/r" && printf '#ifndef Y\n#define BYN_RUNTIME_VERSION 9\n#endif\n' > runtime/bayan-rt.h && git commit -qam "r y")
(cd "$t/wts/dev5" && printf '#ifndef Z\n#define BYN_RUNTIME_VERSION 5\n#endif\n' > runtime/bayan-rt.h && git commit -qam "dev z")
(cd "$t/wts/r" && git -c rerere.enabled=false merge -q tmp-dev5 > /dev/null 2>&1)
bash "$rv" "$t/wts/r" r > /dev/null 2>&1; rc=$?
check "rtver refuses a conflict that is not only the version (rc $rc)" '[ $rc -eq 1 ]'
(cd "$t/wts/r" && git merge --abort && git reset -q --hard)

# --- the queue with the real land-branch: a lands (CHANGELOG keep-both), b conflicts, c still lands after it
worker a src/a.txt 'a'; (cd "$t/wts/a" && printf '# Changelog\n\n- a entry\n- base\n' > CHANGELOG.md && git commit -qam "a log")
worker b src/x.txt '// a comment from b'
worker c src/c.txt 'c'
dev_commit CHANGELOG.md '# Changelog

- dev entry
- base'
dev_commit src/x.txt '// a comment from dev'
for w in a b c; do bash "$lq" add "$w" wp1 warm abc1234 "merge: $w (worker/$w)" > /dev/null; done
check "status lists 3 pending" 'bash "$lq" status 2> /dev/null | grep -qx "pending: 3"'
check "status flags pending entries with no runner" '! bash "$lq" status > /dev/null'
bash "$lq" run > "$t/run1.log" 2>&1; rc=$?
check "run exits 0 after a failed entry (rc $rc)" '[ $rc -eq 0 ]'
check "entries ran in order" '[ "$(awk -F"\t" "{print \$3}" "$Q/results.tsv" | tr "\n" " ")" = "a b c " ]'
check "a landed and pushed (got $(res 1))" 'res 1 | grep -q "^landed|pushed|[0-9a-f]\{40\}$"'
check "b failed on its conflict file (got $(res 2))" '[ "$(res 2)" = "failed|CONFLICT src/x.txt|" ]'
check "b's worktree is not left mid-merge" '[ ! -f "$(git -C "$t/wts/b" rev-parse --git-dir)/MERGE_HEAD" ] && [ -z "$(git -C "$t/wts/b" status --porcelain --untracked-files=no)" ]'
check "c landed after b failed (got $(res 3))" 'res 3 | grep -q "^landed|pushed|"'
check "the pushed sha is c's landing, dev's tip and origin's dev" \
  '[ "$(res 3 | cut -d"|" -f3)" = "$(git -C "$t/main" rev-parse dev)" ] && [ "$(git -C "$t/origin.git" rev-parse dev)" = "$(git -C "$t/main" rev-parse dev)" ]'
check "dev holds both landings as --no-ff merges" 'git -C "$t/main" log --merges --format=%s dev | grep -qx "merge: a (worker/a)" && git -C "$t/main" log --merges --format=%s dev | grep -qx "merge: c (worker/c)"'
check "CHANGELOG keeps both sides, no markers" 'grep -q "a entry" "$t/main/CHANGELOG.md" && grep -q "dev entry" "$t/main/CHANGELOG.md" && ! grep -q "^[<=>]\{7\}" "$t/main/CHANGELOG.md"'
check "the expected-file commit names its cause" 'git -C "$t/main" log --format=%s dev | grep -qx "test: expected output after merging dev (cause: abc1234)"'
check "the bootstrap regen ran at landing" 'git -C "$t/main" log --format=%s dev | grep -qx "chore(bootstrap): regenerate"'
check "the leak-shape gate ran before the regen" 'grep -qx leakshapes "$STUB_LOG" && [ "$(tail -1 "$STUB_LOG")" = regen ]'
check "the runner left no lock or running file" '[ ! -d "$Q/runner.lock" ] && [ ! -f "$Q/running" ]'
check "status shows the results" 'bash "$lq" status | grep -q "CONFLICT src/x.txt"'

# --- disk floor: the env-check refusal prunes finished clones before retrying, then records the failure
worker d src/d.txt 'd'
bash "$lq" add d wp1 warm abc1234 "merge: d" > /dev/null
: > "$STUB_LOG"
STUB_MODE=disk LANDQ_ENV_TRIES=2 LANDQ_ENV_WAIT=0 bash "$lq" run > "$t/disk.log" 2>&1
check "disk floor is the reason (got $(res 4))" 'res 4 | grep -q "^failed|DISK FLOOR on wp1: env-check: disk: 3 GB free"'
check "disk floor was retried once" '[ "$(grep -c golden "$STUB_LOG")" = 2 ]'
check "disk floor pruned before retrying" '[ "$(grep -c prune "$STUB_LOG")" = 1 ] && [ "$(grep -v leakshapes "$STUB_LOG" | tr "\n" " ")" = "golden prune golden " ]'
check "disk floor logged pruned clones" 'grep -q "in-clone: prune: deleted: old-clone 1024 MB" "$Q"/logs/4-*.log'

# --- retry and drop
bash "$lq" add c2 wp1 warm abc1234 "merge: c2" > /dev/null
check "drop a pending entry" 'bash "$lq" drop c2 > /dev/null && [ "$(res 5)" = "dropped|by hand|" ]'
check "drop refuses a landed entry" '! bash "$lq" drop 1 2> /dev/null'
check "retry refuses a landed entry" '! bash "$lq" retry 1 2> /dev/null'
check "retry a failed entry by worker id queues a copy" 'bash "$lq" retry d | grep -q "^queued 6: d (retry of 4)"'
LANDQ_ENV_TRIES=1 bash "$lq" run > /dev/null 2>&1
check "the retried entry lands (got $(res 6))" 'res 6 | grep -q "^landed|"'
check "a dropped entry never runs" '[ -z "$(awk -F"\t" "\$2 == 5 && \$4 != \"dropped\"" "$Q/results.tsv")" ]'

# --- one runner: a second refuses while the first lands; status shows the running entry
cat > "$t/stub/lb.sh" <<EOF
#!/usr/bin/env bash
echo "\$1" >> "$t/order"
while [ ! -f "$t/go" ]; do sleep 0.1; done
case "\$1" in (bad*) echo "FAIL: CONFLICT x.c"; exit 1 ;; esac
echo LANDED
EOF
export LANDQ_LAND_BRANCH="$t/stub/lb.sh" LANDQ_PUSH=0
for w in s1 bad2 s3; do bash "$lq" add "$w" wp1 warm abc1234 "m $w" > /dev/null; done
bash "$lq" run > "$t/run2.log" 2>&1 & bg=$!
i=0; while [ ! -f "$Q/running" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
bash "$lq" run > "$t/run3.out" 2>&1; rc=$?
check "a second runner refuses (rc $rc)" '[ $rc -eq 3 ] && grep -q "already running (pid $bg" "$t/run3.out"'
check "status shows the running entry and a live heartbeat" 'out=$(bash "$lq" status); echo "$out" | grep -q "^running: 7 s1 for 0 min" && echo "$out" | grep -q "^runner pid $bg, heartbeat"'
check "the heartbeat is rewritten every LANDQ_HEARTBEAT s" 'h1=$(cat "$Q/heartbeat"); sleep 2.2; [ "$(cat "$Q/heartbeat")" -gt "$h1" ]'
touch "$t/go"; wait $bg; bg=""
check "stub entries ran in order, the failed one did not stop the queue" '[ "$(tr "\n" " " < "$t/order")" = "s1 bad2 s3 " ]'
check "stub results" '[ "$(res 8)" = "failed|CONFLICT x.c|" ] && res 9 | grep -q "^landed|not pushed"'

# --- a dead runner's lock is taken over; an entry it left running is recorded as interrupted
sh -c 'exit 0' & dead=$!; wait $dead
mkdir "$Q/runner.lock"; echo "$dead" > "$Q/runner.lock/pid"
bash "$lq" add s4 wp1 warm abc1234 "m s4" > /dev/null
bash "$lq" add s5 wp1 warm abc1234 "m s5" > /dev/null
printf '11\ts5\t%s\n' "$(date +%s)" > "$Q/running"
bash "$lq" run > "$t/run4.log" 2>&1; rc=$?
check "a dead runner's lock is taken over (rc $rc)" '[ $rc -eq 0 ] && grep -q "took over" "$t/run4.log" && res 10 | grep -q "^landed|"'
check "an entry left running is recorded as interrupted" '[ "$(awk -F"\t" "\$2 == 11" "$Q/results.tsv" | tail -1 | cut -f4,5 | cut -c1-18)" = "failed	INTERRUPTED" ]'

# --- stalls: a stale heartbeat, an entry past 90 minutes
sleep 300 & live=$!; bg=$live
mkdir "$Q/runner.lock"; echo "$live" > "$Q/runner.lock/pid"
echo $(( $(date +%s) - 600 )) > "$Q/heartbeat"
out=$(bash "$lq" status); rc=$?
check "a heartbeat 10 min old is STALLED (rc $rc)" '[ $rc -eq 1 ] && echo "$out" | grep -q "^STALLED runner pid $live: heartbeat 6[0-9][0-9]s old"'
date +%s > "$Q/heartbeat"
printf '12\tslow\t%s\n' $(( $(date +%s) - 91 * 60 )) > "$Q/running"
out=$(bash "$lq" status); rc=$?
check "an entry running 91 min is STALLED (rc $rc)" '[ $rc -eq 1 ] && echo "$out" | grep -q "^STALLED entry 12 slow: running 91 min"'
printf '12\tslow\t%s\n' $(( $(date +%s) - 60 )) > "$Q/running"
check "a fresh heartbeat and a short entry are not STALLED" 'bash "$lq" status > /dev/null'
kill $live; wait $live 2> /dev/null; bg=""
rm -rf "$Q/runner.lock" "$Q/running"

# --- leak shapes: a leak the gate finds fails the landing before the regen
worker k src/k.txt 'k'
bash "$lq" add k wp1 warm abc1234 "merge: k" > /dev/null
: > "$STUB_LOG"
env -u LANDQ_LAND_BRANCH STUB_MODE=leaks bash "$lq" run > /dev/null 2>&1
kres=$(awk -F'\t' '$3 == "k" { print $4 "|" $5 }' "$Q/results.tsv" | tail -1)
check "a leak-shape failure is the reason (got $kres)" '[ "$kres" = "failed|LEAK SHAPES FAILED" ]'
check "no regen after a leak-shape failure" 'grep -qx leakshapes "$STUB_LOG" && ! grep -qx regen "$STUB_LOG"'

# --- transient failures retry: the transport to the host, a memory refusal, index.lock on the merge into dev, the push
worker n src/n.txt 'n'
bash "$lq" add n wp1 warm abc1234 "merge: n" > /dev/null
: > "$STUB_LOG"; rm -f "$STUB_LOG".*
touch "$t/main/.git/index.lock"
cat > "$t/origin.git/hooks/pre-receive" <<EOF
#!/bin/sh
[ -f "$t/pushed-once" ] && exit 0
touch "$t/pushed-once"; echo "Connection reset by peer"; exit 1
EOF
chmod +x "$t/origin.git/hooks/pre-receive"
( i=0; until grep -qs "transient: merge into dev" "$Q"/logs/*-n.log || [ $i -gt 300 ]; do sleep 0.1; i=$((i + 1)); done; rm -f "$t/main/.git/index.lock" ) &
STUB_FAILS="golden:net:2 regen:mem:1" LANDQ_TX_WAIT=0.2 LANDQ_ENV_WAIT=0 env -u LANDQ_LAND_BRANCH LANDQ_PUSH=1 bash "$lq" run > "$t/tx.log" 2>&1
wait
nlog=$(ls "$Q"/logs/*-n.log)
check "transient failures land the entry, pushed (got $(resw n))" '[ "$(resw n)" = "landed|pushed" ]'
check "golden retried twice after a transport failure" '[ "$(grep -cx golden "$STUB_LOG")" = 3 ] && [ "$(grep -c "^transient: run.sh golden on wp1: ssh: connect to host wp1 port 22: Connection reset" "$nlog")" = 2 ]'
check "a memory refusal waits and retries" '[ "$(grep -cx regen "$STUB_LOG")" = 2 ] && grep -q "^env-check refused on the host; retry 1/6" "$nlog"'
check "index.lock on the merge into dev is retried" 'grep -q "^transient: merge into dev; retry 1/3" "$nlog" && git -C "$t/main" log -1 --format=%s dev | grep -qx "merge: n"'
check "a push reset by the network is retried" 'grep -q "^transient: push; retry 1/3" "$nlog" && [ "$(git -C "$t/origin.git" rev-parse dev)" = "$(git -C "$t/main" rev-parse dev)" ]'
worker n2 src/n2.txt 'n2'
bash "$lq" add n2 wp1 warm abc1234 "merge: n2" > /dev/null
STUB_FAILS="golden:net:9" LANDQ_TX_TRIES=1 LANDQ_TX_WAIT=0 env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "a transport failure past the tries fails the entry (got $(resw n2))" '[ "$(resw n2)" = "failed|HOST UNREACHABLE wp1: ssh: connect to host wp1 port 22: Connection reset by peer" ]'
rm -f "$t/origin.git/hooks/pre-receive"

# --- scope: a branch touching only docs, fragments and scripts skips golden, leak shapes and regen
worker sd docs/guide.md 'guide'
(cd "$t/wts/sd" && mkdir -p changelog.d scripts && printf 'section: Added\n- x\n' > changelog.d/x.md && printf 'echo\n' > scripts/y.sh && git add -A && git commit -qm "sd more")
bash "$lq" add sd wp1 warm abc1234 "merge: sd" > /dev/null
: > "$STUB_LOG"; : > "$STUB_LOG.h"
env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
sdlog=$(ls "$Q"/logs/*-sd.log)
check "a docs-and-scripts branch lands (got $(resw sd))" '[ "$(resw sd)" = "landed|not pushed (LANDQ_PUSH=0)" ]'
check "it ran only the docs check and the script tests, on two hosts at once" '[ "$(grep -c "^start suite" "$STUB_LOG.h")" = 2 ] && [ "$(sort -u "$STUB_LOG")" = suite ] && grep -qx "start suite bayan-test01" "$STUB_LOG.h"'
check "it printed why" 'grep -q "^scope: docs and scripts only (3 paths under docs/.*: no golden, leak shapes or regen" "$sdlog"'
worker sf docs/other.md 'other'
bash "$lq" add sf wp1 warm abc1234 "merge: sf" > /dev/null
STUB_MODE=suitefail env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "a failing docs check fails the entry (got $(resw sf))" '[ "$(resw sf)" = "failed|DOCS CHECK FAILED" ]'
worker sm docs/m.md 'm'
(cd "$t/wts/sm" && printf 'm\n' > tests/cases/run/m.stdout && printf 'fn main() {}\n' > tests/cases/run/m.byn && git add -A && git commit -qm "sm case")
bash "$lq" add sm wp1 warm abc1234 "merge: sm" > /dev/null
: > "$STUB_LOG"; : > "$STUB_LOG.lsargs"
env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "a branch touching tests/ runs the full landing (got $(resw sm))" 'resw sm | grep -q "^landed|" && [ "$(sort "$STUB_LOG" | tr "\n" " ")" = "golden leakshapes regen suite suite " ] && grep -q "^scope: full: tests/cases/run/m\\." "$Q"/logs/*-sm.log'
check "changed run/*.byn cases are passed to leakshapes" 'grep -qx "run/m" "$STUB_LOG.lsargs"'

# --- overlap: leak shapes run on the side host while golden runs; a side host that cannot run it falls back to the golden host
worker ov src/ov.txt 'ov'
bash "$lq" add ov wp1 warm abc1234 "merge: ov" > /dev/null
: > "$STUB_LOG"; : > "$STUB_LOG.h"
STUB_SLEEP=1 env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "overlap: the entry lands (got $(resw ov))" 'resw ov | grep -q "^landed|"'
check "overlap: leak shapes ran on bayan-test01 while golden ran on wp1" '[ "$(head -2 "$STUB_LOG.h" | sort | tr "\n" " ")" = "start golden wp1 start leakshapes bayan-test01 " ]'
check "overlap: regen started after both ended" '[ "$(grep -n "^start regen" "$STUB_LOG.h" | cut -d: -f1)" -gt "$(grep -n "^end \(golden\|leakshapes\)" "$STUB_LOG.h" | tail -1 | cut -d: -f1)" ]'
worker ob src/ob.txt 'ob'
bash "$lq" add ob bayan-test01 warm abc1234 "merge: ob" > /dev/null
: > "$STUB_LOG"; : > "$STUB_LOG.h"; rm -f "$STUB_LOG".leakshapes
STUB_FAILS="leakshapes:net:1" LANDQ_TX_WAIT=0 env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "overlap: golden on bayan-test01 puts leak shapes on wp1" 'grep -qx "start leakshapes wp1" "$STUB_LOG.h"'
check "overlap: an unreachable side host falls back to the golden host (got $(resw ob))" 'resw ob | grep -q "^landed|" && [ "$(grep "^start leakshapes" "$STUB_LOG.h" | tr "\n" " ")" = "start leakshapes wp1 start leakshapes bayan-test01 " ] && grep -q "^side: the side host could not run leakshapes (HOST UNREACHABLE wp1" "$Q"/logs/*-ob.log'
worker on src/on.txt 'on'
bash "$lq" add on wp1 warm abc1234 "merge: on" > /dev/null
: > "$STUB_LOG.h"
LANDQ_SIDE_HOSTS="" env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "LANDQ_SIDE_HOSTS empty runs leak shapes after golden on the golden host" 'resw on | grep -q "^landed|" && [ "$(grep "^start" "$STUB_LOG.h" | tr "\n" " ")" = "start golden wp1 start suite wp1 start suite wp1 start leakshapes wp1 start regen wp1 " ]'

# --- merge train: two pending entries land together, each with its own --no-ff merge, tested once, one push
worker t1 src/t1.txt 't1'; (cd "$t/wts/t1" && printf '# Changelog\n\n- t1 entry\n- base\n' > CHANGELOG.md && git commit -qam "t1 log")
worker t2 src/t2.txt 't2'; (cd "$t/wts/t2" && printf '# Changelog\n\n- t2 entry\n- base\n' > CHANGELOG.md && git commit -qam "t2 log")
bash "$lq" add t1 wp1 warm abc1234 "merge: t1 (worker/t1)" > /dev/null
bash "$lq" add t2 wp1 warm def5678 "merge: t2 (worker/t2)" > /dev/null
: > "$STUB_LOG"; before=$(git -C "$t/main" rev-parse dev)
env -u LANDQ_TRAIN -u LANDQ_LAND_BRANCH LANDQ_PUSH=1 bash "$lq" run > "$t/train.log" 2>&1  # the train is on by default
check "train: both entries landed in one train (got $(resw t1), $(resw t2))" 'resw t1 | grep -q "^landed|pushed (train [0-9]*\.\.[0-9]*)$" && [ "$(resw t1 | cut -d"|" -f2)" = "$(resw t2 | cut -d"|" -f2)" ]'
check "train: golden, script tests, test blocks, leak shapes and regen ran once" '[ "$(sort "$STUB_LOG" | tr "\n" " ")" = "golden leakshapes regen suite suite " ]'
check "train: each branch has its own --no-ff merge, in queue order" '[ "$(git -C "$t/main" log --first-parent --merges --reverse --format=%s "$before"..dev | tr "\n" "/")" = "merge: t1 (worker/t1)/merge: t2 (worker/t2)/" ]'
check "train: each result names its merge commit" '[ "$(git -C "$t/main" log -1 --format=%s "$(awk -F"\t" "\$3 == \"t2\"" "$Q/results.tsv" | cut -f6)")" = "merge: t2 (worker/t2)" ]'
check "train: CHANGELOG keeps both branches' entries" 'grep -q "t1 entry" "$t/main/CHANGELOG.md" && grep -q "t2 entry" "$t/main/CHANGELOG.md" && ! grep -q "^[<=>]\{7\}" "$t/main/CHANGELOG.md"'
check "train: pushed, and the train worktree is gone" '[ "$(git -C "$t/origin.git" rev-parse dev)" = "$(git -C "$t/main" rev-parse dev)" ] && [ ! -d "$t/main/tmp/land-train" ]'
check "train: the regen commit is on dev" 'git -C "$t/main" log -1 --format=%s dev | grep -qx "chore(bootstrap): regenerate"'
# a failed train falls back to one by one
worker t3 src/t3.txt 't3'; worker t4 src/t4.txt 't4'
bash "$lq" add t3 wp1 warm abc1234 "merge: t3" > /dev/null
bash "$lq" add t4 wp1 warm abc1234 "merge: t4" > /dev/null
: > "$STUB_LOG"; rm -f "$STUB_LOG".golden
LANDQ_TRAIN=1 STUB_FAILS="golden:fail:1" env -u LANDQ_LAND_BRANCH bash "$lq" run > "$t/train2.log" 2>&1
check "train: a failed train is reported" 'grep -q "train [0-9]*\.\.[0-9]* failed (GOLDEN FAILED); landing its entries one by one" "$t/train2.log"'
check "train: after it, each entry lands on its own (got $(resw t3), $(resw t4))" '[ "$(resw t3)" = "landed|not pushed (LANDQ_PUSH=0)" ] && [ "$(resw t4)" = "landed|not pushed (LANDQ_PUSH=0)" ] && [ "$(grep -cx golden "$STUB_LOG")" = 3 ]'
# LANDQ_TRAIN=0 never trains
worker t5 src/t5.txt 't5'; worker t6 src/t6.txt 't6'
bash "$lq" add t5 wp1 warm abc1234 "merge: t5" > /dev/null; bash "$lq" add t6 wp1 warm abc1234 "merge: t6" > /dev/null
: > "$STUB_LOG"
LANDQ_TRAIN=0 env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "LANDQ_TRAIN=0 lands one at a time" '[ "$(grep -cx golden "$STUB_LOG")" = 2 ] && resw t6 | grep -q "^landed|not pushed (LANDQ_PUSH=0)$"'

# a runner stopped during a train records every entry of it as interrupted; status lists the train
printf '901\tx1\t%s\n902\tx2\t%s\n' "$(date +%s)" "$(date +%s)" > "$Q/running"
check "status lists a running train" 'bash "$lq" status 2> /dev/null | grep -qx "train: x1 x2 "'
LANDQ_TRAIN=1 env -u LANDQ_LAND_BRANCH bash "$lq" run > /dev/null 2>&1
check "an interrupted train fails all its entries" '[ "$(awk -F"\t" "\$2 >= 901 && \$4 == \"failed\"" "$Q/results.tsv" | grep -c INTERRUPTED)" = 2 ]'

# --- never find the runner by command line
check "no pgrep in the landing scripts" '! grep -v "^ *#" "$root"/scripts/agents/land-queue.sh "$root"/scripts/agents/land-branch.sh | grep -q pgrep'

echo "land-queue.test: $npass passed, $nfail failed"
[ $nfail -eq 0 ]

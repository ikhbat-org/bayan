#!/usr/bin/env bash
# The landing queue: worker branches land into dev one at a time, in the order they were added.
#   scripts/agents/land-queue.sh add <worker-id> <host> <clone> <cause-sha> "<merge message>"
#   scripts/agents/land-queue.sh run       the single runner: lands every pending entry, then exits
#   scripts/agents/land-queue.sh status    the running entry and its age, pending entries, the last 10 results; exit 1 on STALLED
#   scripts/agents/land-queue.sh retry <id> | drop <id>    <id>: an entry number, or a worker id (its newest entry)
# State lives in <git-common-dir>/bayan-land-queue/ (never committed): queue.tsv (one line per entry: id, worker, host,
# clone, cause, message, added), results.tsv (time, id, worker, landed|failed|dropped, reason, sha), running (the entry
# being landed and its start), heartbeat (epoch, rewritten every LANDQ_HEARTBEAT s, 60), runner.lock/ (the runner's pid)
# and logs/<id>-<worker>.log. Each entry runs scripts/agents/land-branch.sh (LANDQ_LAND_BRANCH overrides it), then
# `git push origin dev` from the main checkout (LANDQ_REMOTE, origin; LANDQ_PUSH=0 skips the push). A push that fails on a
# lock or the network (scripts/agents/land-transient.sh) is retried LANDQ_TX_TRIES times (3), LANDQ_TX_WAIT s apart (20).
# A failed entry is recorded with its reason and the runner moves on to the next one.
# Merge train (LANDQ_TRAIN, default 1; 0 lands one at a time): when 2 or more entries are pending, the runner lands up to
# LANDQ_TRAIN_MAX (4) of them at once with `land-branch.sh --train` (host and clone of the first): all merged onto dev in
# queue order, each with its own --no-ff merge and message, tested once, one push (log logs/train-<first>-<last>.log). If
# the train fails, its entries land one by one (no bisection), and no new train starts before they are done.
# One runner: `run` takes runner.lock/ with mkdir and refuses (exit 3) while the pid in it is alive; a dead pid's lock
# is taken over. Nothing here looks for processes by command line (`pgrep -f` matches the waiter's own command line,
# which once left the queue idle for 4 hours). `status` reports STALLED when the runner's heartbeat is older than
# LANDQ_STALE_HEARTBEAT s (300), an entry has run longer than LANDQ_STALE_ENTRY s (5400), or entries wait with no runner.
# Shell, not a Bayān program in tools/ (decision 012 §1): it lands the compiler itself and must not depend on it building.
# The body is one function, read whole before it runs, because a landing can rewrite this file under the running bash.
set -uo pipefail

land_queue() {
  local here; here="$(cd "$(dirname "$0")" && pwd)"
  local common; common="$(cd "$(git rev-parse --git-common-dir 2> /dev/null)" 2> /dev/null && pwd)" \
    || { echo "land-queue: not in a git repo" >&2; exit 2; }
  local main; main="$(dirname "$common")"
  Q="$common/bayan-land-queue"
  mkdir -p "$Q/logs" || exit 2
  touch "$Q/queue.tsv" "$Q/results.tsv"
  # shellcheck source=scripts/agents/land-transient.sh
  . "$here/land-transient.sh" || exit 2
  local cmd=${1:-}; [ $# -gt 0 ] && shift
  case "$cmd" in
    (add) [ $# -eq 5 ] || usage; q_add "$@" ;;
    (run) [ $# -eq 0 ] || usage; q_run "$here" "$main" ;;
    (status) [ $# -eq 0 ] || usage; q_status ;;
    (retry) [ $# -eq 1 ] || usage; q_retry "$1" ;;
    (drop) [ $# -eq 1 ] || usage; q_drop "$1" ;;
    (*) usage ;;
  esac
}

usage() {
  echo "usage: scripts/agents/land-queue.sh add <worker-id> <host> <clone> <cause-sha> \"<msg>\" | run | status | retry <id> | drop <id>" >&2
  exit 2
}
now() { date +%s; }
stamp() { date '+%Y-%m-%dT%H:%M:%S'; }
oneline() { printf '%s' "$1" | tr '\t\n\r' '   '; }

# mutex: a short mkdir lock around every read-modify-write of the queue files (add, retry, drop, the runner's picks)
lock() {
  local i=0
  until mkdir "$Q/mutex" 2> /dev/null; do
    i=$((i + 1))
    if [ $i -gt 300 ]; then echo "land-queue: $Q/mutex held over 30 s; remove it if no land-queue.sh is between steps" >&2; exit 2; fi
    sleep 0.1
  done
}
unlock() { rmdir "$Q/mutex" 2> /dev/null; }

# state <id>: the entry's last result (landed, failed, dropped), "running", or "pending"
state() {
  local r; r=$(awk -F'\t' -v id="$1" '$2 == id { s = $4 } END { print s }' "$Q/results.tsv")
  if [ -n "$r" ]; then echo "$r"; return; fi
  if [ -f "$Q/running" ] && cut -f1 "$Q/running" | grep -qx "$1"; then echo running; else echo pending; fi
}
# pending: the queue lines with no result, in order, the running one left out
pending() {
  local run=""; [ -f "$Q/running" ] && run=" $(cut -f1 "$Q/running" | tr '\n' ' ')"
  awk -F'\t' -v run="$run" 'FILENAME == ARGV[1] { done[$2] = 1; next } !($1 in done) && index(run, " " $1 " ") == 0' "$Q/results.tsv" "$Q/queue.tsv"
}
# resolve <id or worker>: the entry number
resolve() {
  case "$1" in
    (*[!0-9]*|"") awk -F'\t' -v w="$1" '$2 == w { id = $1 } END { print id }' "$Q/queue.tsv" ;;
    (*) awk -F'\t' -v id="$1" '$1 == id { print $1; exit }' "$Q/queue.tsv" ;;
  esac
}
append() {  # append <worker> <host> <clone> <cause> <msg>: a new entry; prints its id
  local id; id=$(awk -F'\t' '$1 + 0 > m { m = $1 + 0 } END { print m + 1 }' "$Q/queue.tsv")
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$id" "$(oneline "$1")" "$(oneline "$2")" "$(oneline "$3")" "$(oneline "$4")" "$(oneline "$5")" "$(now)" >> "$Q/queue.tsv"
  echo "$id"
}
result() {  # result <id> <worker> <outcome> <reason> <sha>
  printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$(stamp)" "$1" "$2" "$3" "$(oneline "$4")" "$5" >> "$Q/results.tsv"
}
runner_pid() {  # the live runner's pid, or nothing
  local p; p=$(cat "$Q/runner.lock/pid" 2> /dev/null) || return 0
  case "$p" in (""|*[!0-9]*) return 0 ;; esac
  kill -0 "$p" 2> /dev/null && echo "$p"
}

q_add() {
  case "$1" in (""|*[!A-Za-z0-9._-]*) echo "land-queue: bad worker id '$1'" >&2; exit 2 ;; esac
  local a; for a in "$@"; do [ -n "$(oneline "$a" | tr -d ' ')" ] || { echo "land-queue: empty argument" >&2; exit 2; }; done
  lock; local id; id=$(append "$@"); unlock
  echo "queued $id: $1 (pending $(pending | wc -l | tr -d ' '))"
  [ -n "$(runner_pid)" ] || echo "no runner is running: start one with  nohup bash scripts/agents/land-queue.sh run >/dev/null 2>&1 &"
}

q_drop() {
  lock
  local id; id=$(resolve "$1")
  [ -n "$id" ] || { unlock; echo "land-queue: no entry $1" >&2; exit 2; }
  local s; s=$(state "$id")
  [ "$s" = pending ] || { unlock; echo "land-queue: entry $id is $s, only a pending entry can be dropped" >&2; exit 1; }
  result "$id" "$(awk -F'\t' -v id="$id" '$1 == id { print $2 }' "$Q/queue.tsv")" dropped "by hand" ""
  unlock; echo "dropped $id"
}

q_retry() {
  lock
  local id; id=$(resolve "$1")
  [ -n "$id" ] || { unlock; echo "land-queue: no entry $1" >&2; exit 2; }
  local s; s=$(state "$id")
  case "$s" in (failed|dropped) ;; (*) unlock; echo "land-queue: entry $id is $s, only a failed or dropped entry can be retried" >&2; exit 1 ;; esac
  local w h c k m
  IFS=$'\t' read -r _ w h c k m _ <<EOF
$(awk -F'\t' -v id="$id" '$1 == id' "$Q/queue.tsv")
EOF
  local nid; nid=$(append "$w" "$h" "$c" "$k" "$m"); unlock
  echo "queued $nid: $w (retry of $id)"
  [ -n "$(runner_pid)" ] || echo "no runner is running: start one with  nohup bash scripts/agents/land-queue.sh run >/dev/null 2>&1 &"
}

# interrupted: an entry left in `running` (its runner died or was stopped) is recorded as failed, never re-run silently
interrupted() {
  [ -f "$Q/running" ] || return 0
  local rid rw
  lock
  while IFS=$'\t' read -r rid rw _; do
    [ -n "$rid" ] && result "$rid" "$rw" failed "INTERRUPTED (the runner stopped during it; its worktree may be mid-merge)" ""
  done < "$Q/running"
  rm -f "$Q/running"; unlock
}

# q_train <land-branch> <main> <off>: lands the pending entries (ids above <off>, at most LANDQ_TRAIN_MAX) as one train.
# 0 landed (results written), 1 failed (nothing written; the entries stay pending; train-last holds the last id), 2 no train
q_train() {
  local lb=$1 main=$2 off=$3 lines ids args=() id w h c k m th="" tc="" first last log rc reason sha now0
  lock
  lines=$(pending | awk -F'\t' -v off="$off" '$1 + 0 > off + 0' | head -"${LANDQ_TRAIN_MAX:-4}")
  if [ -z "$lines" ] || [ "$(printf '%s\n' "$lines" | wc -l | tr -d ' ')" -lt 2 ]; then unlock; return 2; fi
  now0=$(now); : > "$Q/running"
  while IFS=$'\t' read -r id w h c k m _; do
    [ -n "$th" ] || { th=$h; tc=$c; first=$id; }
    last=$id; args+=("$w" "$k" "$m")
    printf '%s\t%s\t%s\n' "$id" "$w" "$now0" >> "$Q/running"
  done <<EOF
$lines
EOF
  unlock
  log="$Q/logs/train-$first-$last.log"
  echo "$(stamp) landing a train $first..$last: $(cut -f2 "$Q/running" | tr '\n' ' ')(log $log)"
  ( cd "$main" && bash "$lb" --train "$th" "$tc" "${args[@]}" ) >> "$log" 2>&1
  rc=$?
  if [ $rc -ne 0 ]; then
    reason=$(sed -n 's/^FAIL: //p' "$log" | tail -1)
    echo "$(stamp) train $first..$last failed (${reason:-land-branch exit $rc}); landing its entries one by one"
    echo "$last" > "$Q/train-last"
    lock; rm -f "$Q/running"; unlock
    return 1
  fi
  sha=$(git -C "$main" rev-parse dev 2> /dev/null)
  reason="not pushed (LANDQ_PUSH=0)"
  if [ "${LANDQ_PUSH:-1}" != 0 ]; then
    if push_dev "$main" "$log"; then reason="pushed"; else reason="PUSH FAILED (landed locally; push dev by hand)"; fi
  fi
  lock
  while IFS=$'\t' read -r id w _; do
    [ -n "$id" ] || continue
    result "$id" "$w" landed "$reason (train $first..$last)" "$(awk -v w="$w" '$1 == "TRAIN-LANDED" && $2 == w { s = $3 } END { print s }' "$log")"
    ln -sf "train-$first-$last.log" "$Q/logs/$id-$w.log"
    n=$((n + 1))
  done < "$Q/running"
  rm -f "$Q/running"; unlock
  echo "$(stamp) train $first..$last: landed $reason $sha"
  return 0
}

# push_dev <main> <log>: push dev, retrying a lock or network failure
push_dev() {
  local try=1 out
  while :; do
    out=$(cd "$1" && GIT_ALLOW_PROTECTED=1 git push "${LANDQ_REMOTE:-origin}" dev 2>&1) && { printf '%s\n' "$out" >> "$2"; return 0; }
    printf '%s\n' "$out" >> "$2"
    transient "$out" && [ "$try" -le "${LANDQ_TX_TRIES:-3}" ] || return 1
    echo "transient: push; retry $try/${LANDQ_TX_TRIES:-3} in ${LANDQ_TX_WAIT:-20}s" >> "$2"
    try=$((try + 1)); sleep "${LANDQ_TX_WAIT:-20}"
  done
}

q_run() {
  local here=$1 main=$2 me=$$
  local lk="$Q/runner.lock"
  if ! mkdir "$lk" 2> /dev/null; then
    local p; p=$(runner_pid)
    if [ -n "$p" ]; then
      echo "land-queue: a runner is already running (pid $p, since $(cat "$lk/started" 2> /dev/null)); not starting another" >&2
      exit 3
    fi
    # a dead runner's lock: move it aside (one taker wins the rename), then take it
    mv "$lk" "$Q/runner.lock.dead.$me" 2> /dev/null && rm -rf "$Q/runner.lock.dead.$me"
    mkdir "$lk" 2> /dev/null || { echo "land-queue: another runner took the lock" >&2; exit 3; }
    echo "land-queue: took over the lock of a dead runner"
  fi
  echo "$me" > "$lk/pid"; stamp > "$lk/started"
  interrupted
  now > "$Q/heartbeat"
  local hb=${LANDQ_HEARTBEAT:-60}
  ( while kill -0 "$me" 2> /dev/null; do now > "$Q/heartbeat"; sleep "$hb"; done ) > /dev/null 2>&1 &
  local hbpid=$!
  trap 'kill '"$hbpid"' 2> /dev/null; interrupted; rm -rf "$Q/runner.lock"' EXIT
  trap 'exit 130' INT TERM HUP
  local lb=${LANDQ_LAND_BRANCH:-$here/land-branch.sh}
  local id w h c k m line log rc reason sha n=0 train_off=0
  while :; do
    if [ "${LANDQ_TRAIN:-1}" != 0 ]; then
      q_train "$lb" "$main" "$train_off"; rc=$?
      case $rc in
        (0) continue ;;          # a train landed; look again
        (1) train_off=$(cat "$Q/train-last" 2> /dev/null || echo 0) ;;  # failed: its entries go one by one
      esac                     # 2: no train (fewer than 2 pending)
    fi
    lock
    line=$(pending | head -1)
    if [ -z "$line" ]; then unlock; break; fi
    IFS=$'\t' read -r id w h c k m _ <<EOF
$line
EOF
    printf '%s\t%s\t%s\n' "$id" "$w" "$(now)" > "$Q/running"
    unlock
    log="$Q/logs/$id-$w.log"
    echo "$(stamp) landing $id: $w (log $log)"
    ( cd "$main" && bash "$lb" "$w" "$h" "$c" "$k" "$m" ) >> "$log" 2>&1
    rc=$?
    reason="" sha=""
    if [ $rc -eq 0 ]; then
      sha=$(git -C "$main" rev-parse dev 2> /dev/null)
      if [ "${LANDQ_PUSH:-1}" != 0 ]; then
        if push_dev "$main" "$log"; then reason="pushed"
        else reason="PUSH FAILED (landed locally; push dev by hand)"; fi
      else reason="not pushed (LANDQ_PUSH=0)"; fi
      lock; result "$id" "$w" landed "$reason" "$sha"; rm -f "$Q/running"; unlock
    else
      reason=$(sed -n 's/^FAIL: //p' "$log" | tail -1)
      [ -n "$reason" ] || reason="land-branch exit $rc, no FAIL line (see $log)"
      lock; result "$id" "$w" failed "$reason" ""; rm -f "$Q/running"; unlock
    fi
    echo "$(stamp) $id $w: $([ $rc -eq 0 ] && echo landed || echo failed) $reason $sha"
    n=$((n + 1))
  done
  echo "$(stamp) queue empty after $n entries"
}

q_status() {
  local t; t=$(now)
  local stall=0 hbmax=${LANDQ_STALE_HEARTBEAT:-300} entmax=${LANDQ_STALE_ENTRY:-5400}
  local p; p=$(runner_pid)
  local hb; hb=$(cat "$Q/heartbeat" 2> /dev/null); case "$hb" in (""|*[!0-9]*) hb=0 ;; esac
  if [ -n "$p" ]; then
    local age=$((t - hb))
    if [ "$age" -gt "$hbmax" ]; then echo "STALLED runner pid $p: heartbeat ${age}s old (over ${hbmax}s)"; stall=1
    else echo "runner pid $p, heartbeat ${age}s ago"; fi
  elif [ -d "$Q/runner.lock" ]; then echo "runner: none (a dead runner left $Q/runner.lock; the next run takes it over)"
  else echo "runner: none"; fi
  if [ -f "$Q/running" ]; then
    local rid rw rs ea
    [ "$(wc -l < "$Q/running" | tr -d ' ')" -gt 1 ] && echo "train: $(cut -f2 "$Q/running" | tr '\n' ' ')"
    while IFS=$'\t' read -r rid rw rs; do
      [ -n "$rid" ] || continue
      case "$rs" in (""|*[!0-9]*) rs=$t ;; esac
      ea=$((t - rs))
      if [ "$ea" -gt "$entmax" ]; then echo "STALLED entry $rid $rw: running $((ea / 60)) min (over $((entmax / 60)) min)"; stall=1
      else echo "running: $rid $rw for $((ea / 60)) min"; fi
      [ -n "$p" ] || { echo "STALLED entry $rid $rw: no live runner"; stall=1; }
    done < "$Q/running"
  fi
  local pend; pend=$(pending)
  local np=0; [ -n "$pend" ] && np=$(printf '%s\n' "$pend" | wc -l | tr -d ' ')
  echo "pending: $np"
  [ -n "$pend" ] && printf '%s\n' "$pend" | awk -F'\t' '{ printf "  %s %s %s/%s cause %s\n", $1, $2, $3, $4, $5 }'
  if [ "$np" -gt 0 ] && [ -z "$p" ]; then echo "STALLED queue: $np pending and no runner (start: nohup bash scripts/agents/land-queue.sh run >/dev/null 2>&1 &)"; stall=1; fi
  echo "last results:"
  tail -10 "$Q/results.tsv" | awk -F'\t' '{ printf "  %s %s %s %s %s %s\n", $1, $2, $3, $4, $5, $6 }'
  return $stall
}

land_queue "$@"; exit $?

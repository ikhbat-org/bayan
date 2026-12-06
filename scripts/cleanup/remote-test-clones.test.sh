#!/usr/bin/env bash
# remote-test-clones on a local fixture root (--host local): an idle matching clone goes; --keep, a recent one, a
# worktree (.git file) and a non-matching name stay; the dry run deletes nothing; unsafe globs and missing --match refuse.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
script="$root/scripts/cleanup/remote-test-clones.sh"
r="$root/tmp/cleanup-rtc-test"
# a failing step must not leave a mode-000 fixture behind
chmod -R u+rwx "$r" 2>/dev/null || true
rm -rf "$r" && mkdir -p "$r"
trap 'chmod -R u+rwx "$r" 2>/dev/null; rm -rf "$r"' EXIT
# fixtures cannot back-date ctime, so most cases drop the ctime half of the idle test; the F4 case turns it back on
export RTC_IGNORE_CTIME=1
for d in t-old t-kept t-recent t-wt other; do mkdir -p "$r/$d/sub" && echo x > "$r/$d/sub/f"; done
mkdir "$r/t-old/.git"
echo "gitdir: /nowhere" > "$r/t-wt/.git"
for d in t-old t-kept t-wt other; do find "$r/$d" -exec touch -t 202001010000 {} +; done
fail() { echo "FAIL: $1"; echo "$out"; exit 1; }
run() { bash "$script" --host local --root "$r" --match 't-*' --keep t-kept "$@"; }

out="$(run)"
echo "$out" | grep -q "^would delete: t-old " || fail "idle clone not listed"
echo "$out" | grep -q "^keep:  t-kept (--keep)$" || fail "--keep not kept"
echo "$out" | grep -q "^keep:  t-recent (changed in the last 2 h)$" || fail "recent not kept"
echo "$out" | grep -q "^keep:  t-wt (a worktree of another repo)$" || fail "worktree not kept"
echo "$out" | grep -q -E ": +other( |$)" && fail "non-matching name considered"
echo "$out" | grep -q "^total: 1 clones" || fail "dry-run total"
[ -d "$r/t-old" ] || fail "dry run deleted"

out="$(run --execute)"
echo "$out" | grep -q "^deleted: t-old " || fail "idle clone not deleted"
[ ! -e "$r/t-old" ] || fail "t-old still there"
for d in t-kept t-recent t-wt other; do [ -d "$r/$d" ] || fail "$d deleted"; done

out="$(run --idle-hours 0 --execute)"
echo "$out" | grep -q "^deleted: t-recent " || fail "--idle-hours 0 kept a recent clone"

for bad in '*' 'a/b' '' ' *' '?*' '**' '*-*' '[a-z]*' 'a*' "it's" 'a b*'; do
  if out="$(bash "$script" --host local --root "$r" --match "$bad" 2>&1)"; then fail "--match '$bad' accepted"; fi
  echo "$out" | grep -q "^refuse:" || fail "--match '$bad' no refusal"
done
if out="$(bash "$script" --host local --root "$r" --match 't-*' --keep 'my clone' --execute 2>&1)"; then fail "--keep with a space accepted"; fi
echo "$out" | grep -q "^refuse:" || fail "--keep with a space no refusal"
for d in t-kept t-wt other; do [ -d "$r/$d" ] || fail "$d deleted by a refused run"; done
if out="$(bash "$script" --host local --root "$r" --match 'my-*' --keep "x'; touch $r/INJECTED; echo '" --execute 2>&1)"; then fail "--keep injection accepted"; fi
[ ! -e "$r/INJECTED" ] || fail "--keep injection ran"
if out="$(bash "$script" --host local --root "$r" --match "it's" 2>&1)"; then fail "--match with a quote accepted"; fi
if out="$(bash "$script" --host local --root "$r" 2>&1)"; then fail "no --match accepted"; fi
if out="$(bash "$script" --host local --root "$r" --match 't-*' --idle-hours x 2>&1)"; then fail "--idle-hours x accepted"; fi
echo "$out" | grep -q "^refuse: --idle-hours takes a whole number" || fail "--idle-hours x text"
for bad in 08 99999999999999999999 153722867280912931 10000 -1 1.5; do
  rc=0; out="$(bash "$script" --host local --root "$r" --match 't-*' --idle-hours "$bad" 2>&1)" || rc=$?
  [ $rc = 2 ] && echo "$out" | grep -q "^refuse: --idle-hours" || fail "--idle-hours $bad rc=$rc"
done
for ok in 0 9999; do bash "$script" --host local --root "$r" --match 't-*' --idle-hours $ok >/dev/null || fail "--idle-hours $ok refused"; done

# missing root and a value flag without its value
rc=0; out="$(bash "$script" --host local --root "$r/nope" --match 't-*' 2>&1)" || rc=$?
[ $rc = 2 ] && echo "$out" | grep -q "^refuse:" || fail "missing root rc=$rc"
rc=0; out="$(bash "$script" --host local --root "$r" --match 2>&1)" || rc=$?
[ $rc = 2 ] && echo "$out" | grep -q "^usage:" || fail "trailing --match rc=$rc"

# symlink to a directory outside the root survives --execute
rm -rf "$r"/* && mkdir -p "$r/outside/keepme" "$r/c"
echo x > "$r/outside/keepme/f"
ln -s "$r/outside" "$r/c/t-link"
touch -t 202001010000 "$r/outside" "$r/outside/keepme" "$r/outside/keepme/f"
out="$(bash "$script" --host local --root "$r/c" --match 't-*' --execute 2>&1)"
echo "$out" | grep -q "^keep:  t-link (a symlink)$" || fail "symlink not kept"
[ -f "$r/outside/keepme/f" ] || fail "symlink target deleted"

# unreadable subtree and a clone with linked worktrees are kept; a failed rm is reported with exit 1
rm -rf "$r"/* && mkdir -p "$r/t-unread/sub" "$r/t-linked/.git/worktrees/w1"
echo x > "$r/t-unread/sub/f"
find "$r" -exec touch -t 202001010000 {} +
chmod 000 "$r/t-unread/sub"
out="$(run --execute)"
chmod 755 "$r/t-unread/sub"
echo "$out" | grep -q "^keep:  t-unread (unreadable, check by hand)$" || fail "unreadable not kept"
[ -d "$r/t-unread" ] || fail "unreadable deleted"
echo "$out" | grep -q "^keep:  t-linked (has linked worktrees)$" || fail "linked worktrees not kept"
[ -d "$r/t-linked" ] || fail "linked deleted"
mkdir -p "$r/t-stuck/sub"; echo x > "$r/t-stuck/sub/f"
find "$r/t-stuck" -exec touch -t 202001010000 {} +
chmod 555 "$r/t-stuck/sub"
rc=0; out="$(run --execute)" || rc=$?
chmod 755 "$r/t-stuck/sub"
echo "$out" | grep -q "^failed: t-stuck$" || fail "failed rm not reported"
[ $rc = 1 ] || fail "failed rm exit $rc"
echo "$out" | grep -q "^total: " || fail "no total after a failed rm"

# F1: an error in the recency test keeps the clone
rm -rf "$r"/* && mkdir -p "$r/t-a" "$r/bin"
touch -t 202001010000 "$r/t-a"
real_find=$(command -v find)
printf '%s\n' '#!/usr/bin/env bash' 'for a in "$@"; do [ "$a" = -mmin ] && exit 1; done' "exec $real_find \"\$@\"" > "$r/bin/find"
chmod +x "$r/bin/find"
out="$(PATH="$r/bin:$PATH" run --execute)"
echo "$out" | grep -q "^keep:  t-a (could not check recency)$" || fail "recency error did not keep"
[ -d "$r/t-a" ] || fail "recency error deleted"
rm -rf "$r/bin"

# F2/F3/F5: process check through a fake proc tree, with the root spelled several ways; exact path match
rm -rf "$r"/* && mkdir -p "$r/c/t-1/sub" "$r/c/t-10/sub" "$r/c/t-2" "$r/proc/123" "$r/proc/456" "$r/proc/self"
find "$r/c" -exec touch -t 202001010000 {} +
real=$(cd "$r/c" && pwd -P)
ln -s "$real/t-10/sub" "$r/proc/456/cwd"
out="$(RTC_PROC_ROOT="$r/proc" bash "$script" --host local --root "$r/c" --match 't-*')"
echo "$out" | grep -q "^keep:  t-10 (a process runs in it)$" || fail "process in t-10 did not keep t-10"
out="$(RTC_PROC_ROOT="$r/proc" bash "$script" --host local --root "$r/c" --match 't-*')"
echo "$out" | grep -q "^would delete: t-1 " || fail "process in t-10 kept t-1 (prefix match)"
ln -s "$real/t-1/sub" "$r/proc/123/cwd"
ln -s "$r/c" "$r/clink"
for spelling in "$r/c" "$r/c/" "$r/clink" "$r/clink/"; do
  out="$(RTC_PROC_ROOT="$r/proc" bash "$script" --host local --root "$spelling" --match 't-*')"
  echo "$out" | grep -q "^keep:  t-1 (a process runs in it)$" || fail "root '$spelling': process in t-1/sub did not keep t-1"
  echo "$out" | grep -q "^would delete: t-2 " || fail "root '$spelling': t-2 not listed"
done
out="$(cd "$r" && RTC_PROC_ROOT="$r/proc" bash "$script" --host local --root c --match 't-*')"
echo "$out" | grep -q "^keep:  t-1 (a process runs in it)$" || fail "relative root: t-1 not kept"
out="$(RTC_PROC_ROOT="$r/proc" bash "$script" --host local --root / --match 'zz-no-such-*')"
echo "$out" | grep -q "^total: 0 clones" || fail "root /"
rm -rf "$r/proc" "$r/clink"

# F4: a clone filled by cp -p has old mtimes but a fresh ctime and is kept (ctime half on)
rm -rf "$r"/* && mkdir -p "$r/src" "$r/t-cp"
echo x > "$r/src/f" && touch -t 202001010000 "$r/src/f"
cp -p "$r/src/f" "$r/t-cp/f"
touch -t 202001010000 "$r/t-cp"
out="$(RTC_IGNORE_CTIME= run)"
echo "$out" | grep -q "^keep:  t-cp (changed in the last 2 h)$" || fail "cp -p clone not kept"

# F6: a file with mode 000 keeps the clone, so does a directory without search permission
rm -rf "$r"/* && mkdir -p "$r/t-f" "$r/t-d/sub" "$r/t-ok"
echo x > "$r/t-f/f"; echo x > "$r/t-d/sub/f"
find "$r" -exec touch -t 202001010000 {} +
chmod 000 "$r/t-f/f"; chmod 600 "$r/t-d/sub"
out="$(run --execute)"
chmod 755 "$r/t-d/sub"; chmod 644 "$r/t-f/f"
echo "$out" | grep -q "^keep:  t-f (unreadable, check by hand)$" || fail "unreadable file not kept"
echo "$out" | grep -q "^keep:  t-d (unreadable, check by hand)$" || fail "unenterable dir not kept"
[ -f "$r/t-f/f" ] && [ -d "$r/t-d" ] || fail "unreadable clone deleted"
[ ! -e "$r/t-ok" ] || fail "readable clone not deleted"

# remote mode through a fake ssh: constant command string, same values and results
mkdir -p "$r/bin" "$r/q'r"
printf '%s\n' '#!/usr/bin/env bash' 'echo "$@" > "$FAKE_SSH_ARGS"' 'exec bash -s' > "$r/bin/ssh"
chmod +x "$r/bin/ssh"
rm -rf "$r/q'r"/* && mkdir -p "$r/q'r/t-old" "$r/q'r/t-kept"
touch -t 202001010000 "$r/q'r/t-old" "$r/q'r/t-kept"
out="$(FAKE_SSH_ARGS="$r/args" PATH="$r/bin:$PATH" bash "$script" --host wp1 --root "$r/q'r" --match 't-*' --keep t-kept --execute)"
[ "$(cat "$r/args")" = "wp1 wsl -d Debian -- bash -s" ] || fail "ssh command not constant: $(cat "$r/args")"
echo "$out" | grep -q "^deleted: t-old " || fail "remote: idle clone not deleted"
echo "$out" | grep -q "^keep:  t-kept (--keep)$" || fail "remote: --keep not kept"
[ ! -e "$r/q'r/t-old" ] && [ -d "$r/q'r/t-kept" ] || fail "remote: wrong clones deleted"

# F8: values that pass the validator but hold shell syntax are never evaluated, locally or through the fake ssh
rm -rf "$r/c" && mkdir -p "$r/c/tt\$(rtc_mark)-a" "$r/c/zz-keep"
printf '%s\n' '#!/usr/bin/env bash' 'touch "$RTC_MARK"' > "$r/bin/rtc_mark"
chmod +x "$r/bin/rtc_mark"
touch -t 202001010000 "$r/c/tt\$(rtc_mark)-a" "$r/c/zz-keep"
export RTC_MARK="$r/MARK" FAKE_SSH_ARGS="$r/args"
for host in local wp1; do
  for k in 'x$(rtc_mark)' 'x`rtc_mark`' 'zz-keep'; do
    for m in 'tt$(rtc_mark)*' 'tt`rtc_mark`*' 'zz-*'; do
      out="$(PATH="$r/bin:$PATH" bash "$script" --host "$host" --root "$r/c" --match "$m" --keep "$k")"
      [ ! -e "$r/MARK" ] || fail "$host: --match '$m' --keep '$k' ran rtc_mark"
    done
  done
  out="$(PATH="$r/bin:$PATH" bash "$script" --host "$host" --root "$r/c" --match 'tt$(rtc_mark)*')"
  echo "$out" | grep -q '^would delete: tt\$(rtc_mark)-a ' || fail "$host: literal match not listed"
done
echo "ok remote-test-clones"

#!/usr/bin/env bash
# remote-test-clones on a local fixture root (--host local): an idle matching clone goes; --keep, a recent one, a
# worktree (.git file) and a non-matching name stay; the dry run deletes nothing; unsafe globs and missing --match refuse.
# Runs the script with "$BASH", so /bin/bash on macOS exercises bash 3.2 end to end. Never reads the host /proc, never ssh.
set -euo pipefail
# grep -q exits on the first match; under pipefail the writer then dies of SIGPIPE (141). Read all input instead.
grepq() { grep "$@" >/dev/null; }
root="$(cd "$(dirname "$0")/../.." && pwd)"
script="$root/scripts/cleanup/remote-test-clones.sh"
r="$root/tmp/cleanup-rtc-test"
p0="$root/tmp/cleanup-rtc-proc"
# a failing step must not leave a mode-000 fixture behind
chmod -R u+rwx "$r" 2>/dev/null || true
rm -rf "$r" "$p0" && mkdir -p "$r"
trap 'chmod -R u+rwx "$r" 2>/dev/null; rm -rf "$r" "$p0"' EXIT
# default fake proc root with one numeric pid entry that has no cwd (a vanished process)
mkdir -p "$p0/999"
export RTC_PROC_ROOT="$p0" FAKE_SSH_PROC="$p0"
# fixtures cannot back-date ctime, so most cases drop the ctime half of the idle test; the F4 case turns it back on
export RTC_IGNORE_CTIME=1
for d in t-old t-kept t-recent t-wt other; do mkdir -p "$r/$d/sub" && echo x > "$r/$d/sub/f"; done
mkdir "$r/t-old/.git"
echo "gitdir: /nowhere" > "$r/t-wt/.git"
for d in t-old t-kept t-wt other; do find "$r/$d" -exec touch -t 202001010000 {} +; done
fail() { echo "FAIL: $1"; echo "$out"; exit 1; }
run() { "$BASH" "$script" --host local --root "$r" --match 't-*' --keep t-kept "$@"; }

out="$(run)"
echo "$out" | grepq "^would delete: t-old " || fail "idle clone not listed"
echo "$out" | grepq "^keep:  t-kept (--keep)$" || fail "--keep not kept"
echo "$out" | grepq "^keep:  t-recent (changed in the last 2 h)$" || fail "recent not kept"
echo "$out" | grepq "^keep:  t-wt (a worktree of another repo)$" || fail "worktree not kept"
echo "$out" | grepq -E ": +other( |$)" && fail "non-matching name considered"
echo "$out" | grepq "^total: 1 clones" || fail "dry-run total"
[ -d "$r/t-old" ] || fail "dry run deleted"

out="$(run --execute)"
echo "$out" | grepq "^deleted: t-old " || fail "idle clone not deleted"
[ ! -e "$r/t-old" ] || fail "t-old still there"
for d in t-kept t-recent t-wt other; do [ -d "$r/$d" ] || fail "$d deleted"; done

out="$(run --idle-hours 0 --execute)"
echo "$out" | grepq "^deleted: t-recent " || fail "--idle-hours 0 kept a recent clone"

for bad in '*' 'a/b' '' ' *' '?*' '**' '*-*' '[a-z]*' 'a*' "it's" 'a b*'; do
  if out="$("$BASH" "$script" --host local --root "$r" --match "$bad" 2>&1)"; then fail "--match '$bad' accepted"; fi
  echo "$out" | grepq "^refuse:" || fail "--match '$bad' no refusal"
done
if out="$("$BASH" "$script" --host local --root "$r" --match 't-*' --keep 'my clone' --execute 2>&1)"; then fail "--keep with a space accepted"; fi
echo "$out" | grepq "^refuse:" || fail "--keep with a space no refusal"
for d in t-kept t-wt other; do [ -d "$r/$d" ] || fail "$d deleted by a refused run"; done
if out="$("$BASH" "$script" --host local --root "$r" --match 'my-*' --keep "x'; touch $r/INJECTED; echo '" --execute 2>&1)"; then fail "--keep injection accepted"; fi
[ ! -e "$r/INJECTED" ] || fail "--keep injection ran"
if out="$("$BASH" "$script" --host local --root "$r" --match "it's" 2>&1)"; then fail "--match with a quote accepted"; fi
if out="$("$BASH" "$script" --host local --root "$r" 2>&1)"; then fail "no --match accepted"; fi
if out="$("$BASH" "$script" --host local --root "$r" --match 't-*' --idle-hours x 2>&1)"; then fail "--idle-hours x accepted"; fi
echo "$out" | grepq "^refuse: --idle-hours takes a whole number" || fail "--idle-hours x text"
for bad in 08 99999999999999999999 153722867280912931 10000 -1 1.5; do
  rc=0; out="$("$BASH" "$script" --host local --root "$r" --match 't-*' --idle-hours "$bad" 2>&1)" || rc=$?
  [ $rc = 2 ] && echo "$out" | grepq "^refuse: --idle-hours" || fail "--idle-hours $bad rc=$rc"
done
for ok in 0 9999; do "$BASH" "$script" --host local --root "$r" --match 't-*' --idle-hours $ok >/dev/null || fail "--idle-hours $ok refused"; done

# missing root and a value flag without its value
rc=0; out="$("$BASH" "$script" --host local --root "$r/nope" --match 't-*' 2>&1)" || rc=$?
[ $rc = 2 ] && echo "$out" | grepq "^refuse:" || fail "missing root rc=$rc"
rc=0; out="$("$BASH" "$script" --host local --root "$r" --match 2>&1)" || rc=$?
[ $rc = 2 ] && echo "$out" | grepq "^usage:" || fail "trailing --match rc=$rc"

# symlink to a directory outside the root survives --execute
rm -rf "$r"/* && mkdir -p "$r/outside/keepme" "$r/c"
echo x > "$r/outside/keepme/f"
ln -s "$r/outside" "$r/c/t-link"
touch -t 202001010000 "$r/outside" "$r/outside/keepme" "$r/outside/keepme/f"
out="$("$BASH" "$script" --host local --root "$r/c" --match 't-*' --execute 2>&1)"
echo "$out" | grepq "^keep:  t-link (a symlink)$" || fail "symlink not kept"
[ -f "$r/outside/keepme/f" ] || fail "symlink target deleted"

# unreadable subtree and a clone with linked worktrees are kept; a failed rm is reported with exit 1 (the clone stays
# quarantined as <name>.rtc-deleting)
rm -rf "$r"/* && mkdir -p "$r/t-unread/sub" "$r/t-linked/.git/worktrees/w1"
echo x > "$r/t-unread/sub/f"
find "$r" -exec touch -t 202001010000 {} +
chmod 000 "$r/t-unread/sub"
out="$(run --execute)"
chmod 755 "$r/t-unread/sub"
echo "$out" | grepq "^keep:  t-unread (unreadable, check by hand)$" || fail "unreadable not kept"
[ -d "$r/t-unread" ] || fail "unreadable deleted"
echo "$out" | grepq "^keep:  t-linked (has linked worktrees)$" || fail "linked worktrees not kept"
[ -d "$r/t-linked" ] || fail "linked deleted"
mkdir -p "$r/t-stuck/sub"; echo x > "$r/t-stuck/sub/f"
find "$r/t-stuck" -exec touch -t 202001010000 {} +
chmod 555 "$r/t-stuck/sub"
rc=0; out="$(run --execute)" || rc=$?
chmod 755 "$r/t-stuck.rtc-deleting/sub"
echo "$out" | grepq "^failed: t-stuck$" || fail "failed rm not reported"
[ $rc = 1 ] || fail "failed rm exit $rc"
echo "$out" | grepq "^total: " || fail "no total after a failed rm"

# F1: an error in the recency test keeps the clone
rm -rf "$r"/* && mkdir -p "$r/t-a" "$r/bin"
touch -t 202001010000 "$r/t-a"
real_find=$(command -v find)
printf '%s\n' '#!/usr/bin/env bash' 'for a in "$@"; do [ "$a" = -mmin ] && exit 1; done' "exec $real_find \"\$@\"" > "$r/bin/find"
chmod +x "$r/bin/find"
out="$(PATH="$r/bin:$PATH" run --execute)"
echo "$out" | grepq "^keep:  t-a (could not check recency)$" || fail "recency error did not keep"
[ -d "$r/t-a" ] || fail "recency error deleted"
rm -rf "$r/bin"

# F2/F3/F5: process check through a fake proc tree, with the root spelled several ways; exact path match
rm -rf "$r"/* && mkdir -p "$r/c/t-1/sub" "$r/c/t-10/sub" "$r/c/t-2" "$r/proc/123" "$r/proc/456" "$r/proc/self"
find "$r/c" -exec touch -t 202001010000 {} +
real=$(cd "$r/c" && pwd -P)
ln -s "$real/t-10/sub" "$r/proc/456/cwd"
out="$(RTC_PROC_ROOT="$r/proc" "$BASH" "$script" --host local --root "$r/c" --match 't-*')"
echo "$out" | grepq "^keep:  t-10 (a process runs in it)$" || fail "process in t-10 did not keep t-10"
out="$(RTC_PROC_ROOT="$r/proc" "$BASH" "$script" --host local --root "$r/c" --match 't-*')"
echo "$out" | grepq "^would delete: t-1 " || fail "process in t-10 kept t-1 (prefix match)"
ln -s "$real/t-1/sub" "$r/proc/123/cwd"
ln -s "$r/c" "$r/clink"
for spelling in "$r/c" "$r/c/" "$r/clink" "$r/clink/"; do
  out="$(RTC_PROC_ROOT="$r/proc" "$BASH" "$script" --host local --root "$spelling" --match 't-*')"
  echo "$out" | grepq "^keep:  t-1 (a process runs in it)$" || fail "root '$spelling': process in t-1/sub did not keep t-1"
  echo "$out" | grepq "^would delete: t-2 " || fail "root '$spelling': t-2 not listed"
done
out="$(cd "$r" && RTC_PROC_ROOT="$r/proc" "$BASH" "$script" --host local --root c --match 't-*')"
echo "$out" | grepq "^keep:  t-1 (a process runs in it)$" || fail "relative root: t-1 not kept"
out="$(RTC_PROC_ROOT="$r/proc" "$BASH" "$script" --host local --root / --match 'zz-no-such-*')"
echo "$out" | grepq "^total: 0 clones" || fail "root /"
rm -rf "$r/proc" "$r/clink"

# F4: a clone filled by cp -p has old mtimes but a fresh ctime and is kept (ctime half on)
rm -rf "$r"/* && mkdir -p "$r/src" "$r/t-cp"
echo x > "$r/src/f" && touch -t 202001010000 "$r/src/f"
cp -p "$r/src/f" "$r/t-cp/f"
touch -t 202001010000 "$r/t-cp"
out="$(RTC_IGNORE_CTIME= run)"
echo "$out" | grepq "^keep:  t-cp (changed in the last 2 h)$" || fail "cp -p clone not kept"

# F6/R5: a file with mode 000 keeps the clone, so does a directory without search permission; same verdicts with the
# GNU -readable path (where find has it) and with the forced batched fallback
! grep -q -e '-exec test' "$script" || fail "a fork per file (-exec test) is back"
# a find without -readable (macOS) gets a shim that maps -readable/-executable to owner permission bits (fixtures are
# owned by the running user), so the GNU branch runs too; the shim leaves a marker when it is used
real_find=$(command -v find); gpath=$PATH
if ! "$real_find" / -xdev -maxdepth 0 -readable >/dev/null 2>&1; then
  mkdir -p "$p0/bin"
  printf '%s\n' "#!$BASH" 'a=(); for x in "$@"; do case "$x" in (-readable) touch "$SHIM_MARK"; a+=(-perm -400) ;; (-executable) a+=(-perm -100) ;; (*) a+=("$x") ;; esac; done' "exec $real_find \"\${a[@]}\"" > "$p0/bin/find"
  chmod +x "$p0/bin/find"; gpath="$p0/bin:$PATH"
fi
export SHIM_MARK="$p0/shim-used"
for nr in "" 1; do
  rm -rf "$r"/* && mkdir -p "$r/t-f" "$r/t-d/sub" "$r/t-ok"
  echo x > "$r/t-f/f"; echo x > "$r/t-d/sub/f"
  find "$r" -exec touch -t 202001010000 {} +
  chmod 000 "$r/t-f/f"; chmod 600 "$r/t-d/sub"
  out="$(PATH="$gpath" RTC_NO_READABLE=$nr run --execute)"
  chmod 755 "$r/t-d/sub"; chmod 644 "$r/t-f/f"
  echo "$out" | grepq "^keep:  t-f (unreadable, check by hand)$" || fail "unreadable file not kept ($nr)"
  echo "$out" | grepq "^keep:  t-d (unreadable, check by hand)$" || fail "unenterable dir not kept ($nr)"
  [ -f "$r/t-f/f" ] && [ -d "$r/t-d" ] || fail "unreadable clone deleted ($nr)"
  [ ! -e "$r/t-ok" ] || fail "readable clone not deleted ($nr)"
  if [ -z "$nr" ] && [ -d "$p0/bin" ]; then [ -e "$SHIM_MARK" ] || fail "GNU -readable branch did not run"; fi
done

# remote mode through a fake ssh: constant command string, same values and results. The fake ssh points the
# generated script's proc root at the fake one; the test-only variables must be unset for a remote host (R2)
mkdir -p "$r/bin" "$r/q'r"
printf '%s\n' "#!$BASH" 'echo "$@" > "$FAKE_SSH_ARGS"' 'sed "s#proc=/proc;#proc=$FAKE_SSH_PROC;#" | "$BASH" -s' > "$r/bin/ssh"
chmod +x "$r/bin/ssh"
unset_rtc=(env -u RTC_IGNORE_CTIME -u RTC_PROC_ROOT -u RTC_NO_READABLE -u RTC_MOUNTINFO)
rm -rf "$r/q'r"/* && mkdir -p "$r/q'r/t-old" "$r/q'r/t-kept"
touch -t 202001010000 "$r/q'r/t-old" "$r/q'r/t-kept"
out="$(FAKE_SSH_ARGS="$r/args" PATH="$r/bin:$PATH" "${unset_rtc[@]}" "$BASH" "$script" --host wp1 --root "$r/q'r" --match 't-*' --keep t-kept --idle-hours 0 --execute)"
[ "$(cat "$r/args")" = "-o ConnectTimeout=30 -o ServerAliveInterval=60 -o LogLevel=ERROR wp1 wsl -d Debian -- bash -lc 'bash -s'" ] || fail "ssh command not constant: $(cat "$r/args")"
echo "$out" | grepq "^deleted: t-old " || fail "remote: idle clone not deleted"
echo "$out" | grepq "^keep:  t-kept (--keep)$" || fail "remote: --keep not kept"
[ ! -e "$r/q'r/t-old" ] && [ -d "$r/q'r/t-kept" ] || fail "remote: wrong clones deleted"
mkdir -p "$r/q'r/t-old"
touch -t 202001010000 "$r/q'r/t-old"
out="$(FAKE_SSH_ARGS="$r/args" PATH="$r/bin:$PATH" "${unset_rtc[@]}" "$BASH" "$script" --host vm --root "$r/q'r" --match 't-*' --keep t-kept --idle-hours 0 --execute)"
[ "$(cat "$r/args")" = "-o ConnectTimeout=30 -o ServerAliveInterval=60 -o LogLevel=ERROR ghosthive incus exec bayan-test01 -- su - bt -c 'bash -s'" ] || fail "vm ssh command: $(cat "$r/args")"
echo "$out" | grepq "^deleted: t-old " || fail "vm: idle clone not deleted"
[ -d "$r/q'r/t-kept" ] || fail "vm: --keep clone deleted"
rm -f "$r/args"
out="$(FAKE_SSH_ARGS="$r/args" PATH="$r/bin:$PATH" "${unset_rtc[@]}" "$BASH" "$script" --host bayan-test01 --root "$r/q'r" --match 't-*' --keep t-kept --idle-hours 0)"
[ "$(cat "$r/args")" = "-o ConnectTimeout=30 -o ServerAliveInterval=60 -o LogLevel=ERROR ghosthive incus exec bayan-test01 -- su - bt -c 'bash -s'" ] || fail "bayan-test01 ssh command: $(cat "$r/args")"
rc=0; out="$("$BASH" "$script" --host nowhere --match 't-*' 2>&1)" || rc=$?
[ $rc = 2 ] || fail "unknown host rc=$rc"

# R2: the test-only variables are refused for a remote host before ssh; empty means unset; local takes only 1 or empty
for v in RTC_IGNORE_CTIME=0 RTC_IGNORE_CTIME=1 RTC_PROC_ROOT="$p0" RTC_NO_READABLE=1 RTC_MOUNTINFO="$r/args"; do
  rm -f "$r/args"; rc=0
  out="$(env "$v" FAKE_SSH_ARGS="$r/args" PATH="$r/bin:$PATH" "$BASH" "$script" --host wp1 --root "$r/q'r" --match 't-*' 2>&1)" || rc=$?
  [ $rc = 2 ] && echo "$out" | grepq "^refuse:" && [ ! -e "$r/args" ] || fail "remote with $v: rc=$rc or ssh called"
done
for bad in 0 yes true 2; do
  rc=0; out="$(RTC_IGNORE_CTIME="$bad" run 2>&1)" || rc=$?
  [ $rc = 2 ] && echo "$out" | grepq "^refuse:" || fail "local RTC_IGNORE_CTIME=$bad rc=$rc"
done
rc=0; out="$(RTC_PROC_ROOT="$r/nope" run 2>&1)" || rc=$?
[ $rc = 2 ] && echo "$out" | grepq "^refuse:" || fail "local missing RTC_PROC_ROOT rc=$rc"
rm -f "$r/args"
out="$(RTC_IGNORE_CTIME= RTC_PROC_ROOT= RTC_NO_READABLE= RTC_MOUNTINFO= FAKE_SSH_ARGS="$r/args" PATH="$r/bin:$PATH" "$BASH" "$script" --host wp1 --root "$r/q'r" --match 't-*' --idle-hours 0)"
[ -e "$r/args" ] && echo "$out" | grepq "^would delete: t-kept " || fail "empty test variables not treated as unset"

# R7: a --host starting with - is refused, ssh is not called
for h in -oProxyCommand=x -x; do
  rm -f "$r/args"; rc=0
  out="$(FAKE_SSH_ARGS="$r/args" PATH="$r/bin:$PATH" "${unset_rtc[@]}" "$BASH" "$script" --host "$h" --root "$r/q'r" --match 't-*' 2>&1)" || rc=$?
  [ $rc = 2 ] && [ ! -e "$r/args" ] || fail "--host $h rc=$rc"
done

# R3: a proc root with no numeric pid entry refuses; nothing is deleted
rm -rf "$r/q'r"/* "$r/eproc" && mkdir -p "$r/q'r/t-old" "$r/eproc/self"
touch -t 202001010000 "$r/q'r/t-old"
rc=0; out="$(RTC_PROC_ROOT="$r/eproc" "$BASH" "$script" --host local --root "$r/q'r" --match 't-*' --idle-hours 0 --execute 2>&1)" || rc=$?
[ $rc = 2 ] && echo "$out" | grepq "^refuse:" && [ -d "$r/q'r/t-old" ] || fail "empty proc root rc=$rc"
rm -rf "$r/eproc"

# R1: a same-user process with an unreadable cwd keeps the clone; an fd link and an exe in the clone keep it; a pid
# dir with no cwd (vanished) blocks nothing. A pid of another user cannot be faked without root: untested.
rm -rf "$r"/* && mkdir -p "$r/c/t-a/sub" "$r/c/t-b/sub" "$r/c/t-c/sub" "$r/c/t-d/sub" "$r/proc/70" "$r/proc/71/fd" "$r/proc/72" "$r/proc/73"
find "$r/c" -exec touch -t 202001010000 {} +
real=$(cd "$r/c" && pwd -P)
ln -s / "$r/proc/71/cwd"; ln -s "$real/t-b/sub" "$r/proc/71/fd/3"
ln -s / "$r/proc/72/cwd"; ln -s "$real/t-c/sub" "$r/proc/72/exe"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c")"
echo "$out" | grepq "^keep:  t-b (a process runs in it)$" || fail "R1b fd link"
echo "$out" | grepq "^keep:  t-c (a process runs in it)$" || fail "R1c exe"
echo "$out" | grepq "^would delete: t-d " || fail "R1d vanished pid blocked"
echo x > "$r/proc/70/cwd"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c" 2>&1)"
echo "$out" | grepq "^keep:  t-a (cannot read process 70)$" || fail "R1a unreadable cwd"
echo "$out" | grepq "No such file or directory" && fail "R1a missing cmdline leaked stderr"
echo "(sd-pam)" > "$r/proc/70/comm"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c" 2>&1)"
echo "$out" | grepq "^would delete: t-a " || fail "R1a sd-pam with unreadable cwd blocked"
echo "sd-pamx" > "$r/proc/70/comm"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c" 2>&1)"
echo "$out" | grepq "^keep:  t-a (cannot read process 70)$" || fail "R1a other comm not kept"
rm -f "$r/proc/70/comm"
printf '/usr/lib/systemd/systemd\0--user\0' > "$r/proc/70/cmdline"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c" 2>&1)"
echo "$out" | grepq "^would delete: t-a " || fail "R1a systemd --user with unreadable cwd blocked"
printf '/usr/lib/systemd/systemd\0--user\0--extra\0' > "$r/proc/70/cmdline"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c" 2>&1)"
echo "$out" | grepq "^keep:  t-a (cannot read process 70)$" || fail "R1a other cmdline not kept"
rm -f "$r/proc/70/cmdline"
# a cwd whose readlink fails with ENOENT (zombie, vanished) does not block: fake readlink fails on it, cd into it sees ENOENT
rm -f "$r/proc/70/cwd"; mkdir -p "$r/proc/90" "$r/bin"
ln -s /nonexistent-rtc-zz "$r/proc/90/cwd"
printf '%s\n' '#!/bin/sh' 'case "$1" in (*/90/cwd) exit 1 ;; esac' "exec $(command -v readlink) \"\$@\"" > "$r/bin/readlink"
chmod +x "$r/bin/readlink"
out="$(PATH="$r/bin:$PATH" RTC_PROC_ROOT="$r/proc" run --root "$r/c")"
echo "$out" | grepq "^would delete: t-a " || fail "R1 ENOENT cwd blocked"
rm -rf "$r/proc"

# R4: a process whose cwd is <clone>.rtc-deleting shows up only after the rename: the clone is renamed back and kept
rm -rf "$r"/* && mkdir -p "$r/c/t-1/sub" "$r/c/t-2" "$r/proc/80"
find "$r/c" -exec touch -t 202001010000 {} +
real=$(cd "$r/c" && pwd -P)
ln -s "$real/t-1.rtc-deleting" "$r/proc/80/cwd"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c" --execute)"
echo "$out" | grepq "^keep:  t-1 (busy after rename)$" || fail "R4 busy after rename"
[ -d "$r/c/t-1/sub" ] && [ ! -e "$r/c/t-1.rtc-deleting" ] || fail "R4 clone not renamed back"
[ ! -e "$r/c/t-2" ] || fail "R4 idle sibling not deleted"
# a leftover from an interrupted run is reported and, being recent here, kept; a taken quarantine name keeps the clone
mkdir -p "$r/c/t-3.rtc-deleting/x" "$r/c/t-4" "$r/c/t-4.rtc-deleting"
touch -t 202001010000 "$r/c/t-4"
out="$(RTC_PROC_ROOT="$r/proc" run --root "$r/c" --execute)"
echo "$out" | grepq "^note:  t-3.rtc-deleting " || fail "R4 leftover not reported"
echo "$out" | grepq "^keep:  t-3.rtc-deleting (changed in the last 2 h)$" || fail "R4 recent leftover not kept"
echo "$out" | grepq "^keep:  t-4 (quarantine name taken)$" || fail "R4 taken quarantine name"
[ -d "$r/c/t-3.rtc-deleting" ] && [ -d "$r/c/t-4" ] || fail "R4 leftover deleted"
rm -rf "$r/proc"

# R8: a repo under the root that borrows objects from a clone keeps it (absolute and relative alternates); a mount
# listed under the clone keeps it (fake mount table; a real mount needs root)
rm -rf "$r"/* && mkdir -p "$r/c/t-lend/.git/objects" "$r/c/t-rel/.git/objects" "$r/c/t-m/mnt" "$r/c/t-free" "$r/c/repo/.git/objects/info" "$r/c/repo2/.git/objects/info"
real=$(cd "$r/c" && pwd -P)
echo "$real/t-lend/.git/objects" > "$r/c/repo/.git/objects/info/alternates"
echo "../../../t-rel/.git/objects" > "$r/c/repo2/.git/objects/info/alternates"
echo "36 35 0:30 / $real/t-m/mnt rw - tmpfs tmpfs rw" > "$r/mi"
find "$r/c" -exec touch -t 202001010000 {} +
out="$(RTC_MOUNTINFO="$r/mi" run --root "$r/c")"
echo "$out" | grepq "^keep:  t-lend (objects borrowed by repo)$" || fail "R8 alternates"
echo "$out" | grepq "^keep:  t-rel (objects borrowed by repo2)$" || fail "R8 relative alternates"
echo "$out" | grepq "^keep:  t-m (has a mount inside)$" || fail "R8 mount"
echo "$out" | grepq "^would delete: t-free " || fail "R8 free clone not listed"
# review 2026-12-07: an unreadable mount table or alternates file keeps the clone, even with --execute
if [ "$(id -u)" != 0 ]; then
  chmod 000 "$r/mi"
  out="$(RTC_MOUNTINFO="$r/mi" run --root "$r/c" --execute)"
  chmod 644 "$r/mi"
  echo "$out" | grepq "^keep:  t-m (could not read the mount table)$" || fail "R8 unreadable mount table"
  echo "$out" | grepq "^keep:  t-free (could not read the mount table)$" || fail "R8 unreadable mount table, free clone"
  [ -d "$r/c/t-m/mnt" ] && [ -d "$r/c/t-free" ] || fail "R8 deleted with an unreadable mount table"
  echo "36 35 0:30 / /nowhere rw - tmpfs tmpfs rw" > "$r/mi"
  chmod 000 "$r/c/repo/.git/objects/info/alternates"
  out="$(RTC_MOUNTINFO="$r/mi" run --root "$r/c")"
  chmod 644 "$r/c/repo/.git/objects/info/alternates"
  echo "$out" | grepq "^keep:  t-free (objects borrowed by repo (alternates unreadable))$" || fail "R8 unreadable alternates"
  chmod 000 "$r/c/repo/.git/objects/info"
  out="$(RTC_MOUNTINFO="$r/mi" run --root "$r/c" --execute)"
  chmod 755 "$r/c/repo/.git/objects/info"
  echo "$out" | grepq "^keep:  t-free (objects borrowed by repo (objects/info unreadable))$" || fail "R8 unsearchable objects/info"
  [ -d "$r/c/t-free" ] || fail "R8 deleted with an unsearchable objects/info"
fi

# R6: local mode runs the body with "$BASH", not the bash first on PATH
rm -rf "$r"/* && mkdir -p "$r/bin" "$r/c/t-x"
printf '%s\n' '#!/bin/sh' 'touch "$RTC_MARK"' > "$r/bin/bash"
chmod +x "$r/bin/bash"
RTC_MARK="$r/MARK" PATH="$r/bin:$PATH" "$BASH" "$script" --host local --root "$r/c" --match 't-*' >/dev/null
[ ! -e "$r/MARK" ] || fail "R6 local mode ran PATH bash"

# F8: values that pass the validator but hold shell syntax are never evaluated, locally or through the fake ssh
rm -rf "$r"/* && mkdir -p "$r/bin" "$r/c/tt\$(rtc_mark)-a" "$r/c/zz-keep"
printf '%s\n' "#!$BASH" 'echo "$@" > "$FAKE_SSH_ARGS"' 'sed "s#proc=/proc;#proc=$FAKE_SSH_PROC;#" | "$BASH" -s' > "$r/bin/ssh"
printf '%s\n' '#!/usr/bin/env bash' 'touch "$RTC_MARK"' > "$r/bin/rtc_mark"
chmod +x "$r/bin/rtc_mark" "$r/bin/ssh"
touch -t 202001010000 "$r/c/tt\$(rtc_mark)-a" "$r/c/zz-keep"
export RTC_MARK="$r/MARK" FAKE_SSH_ARGS="$r/args"
for host in local wp1; do
  if [ $host = local ]; then pre=(); else pre=("${unset_rtc[@]}"); fi
  for k in 'x$(rtc_mark)' 'x`rtc_mark`' 'zz-keep'; do
    for m in 'tt$(rtc_mark)*' 'tt`rtc_mark`*' 'zz-*'; do
      out="$(PATH="$r/bin:$PATH" "${pre[@]+"${pre[@]}"}" "$BASH" "$script" --host "$host" --root "$r/c" --match "$m" --keep "$k" --idle-hours 0)"
      [ ! -e "$r/MARK" ] || fail "$host: --match '$m' --keep '$k' ran rtc_mark"
    done
  done
  out="$(PATH="$r/bin:$PATH" "${pre[@]+"${pre[@]}"}" "$BASH" "$script" --host "$host" --root "$r/c" --match 'tt$(rtc_mark)*' --idle-hours 0)"
  echo "$out" | grepq '^would delete: tt\$(rtc_mark)-a ' || fail "$host: literal match not listed"
done
echo "ok remote-test-clones"

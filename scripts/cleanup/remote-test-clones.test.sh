#!/usr/bin/env bash
# remote-test-clones on a local fixture root (--host local): an idle matching clone goes; --keep, a recent one, a
# worktree (.git file) and a non-matching name stay; the dry run deletes nothing; unsafe globs and missing --match refuse.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
script="$root/scripts/cleanup/remote-test-clones.sh"
r="$root/tmp/cleanup-rtc-test"
rm -rf "$r" && mkdir -p "$r"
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
rm -rf "$r"
echo "ok remote-test-clones"

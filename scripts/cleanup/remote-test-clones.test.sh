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

for bad in '*' 'a/b' ''; do
  if out="$(bash "$script" --host local --root "$r" --match "$bad" 2>&1)"; then fail "--match '$bad' accepted"; fi
  echo "$out" | grep -q "^refuse:" || fail "--match '$bad' no refusal"
done
if out="$(bash "$script" --host local --root "$r" 2>&1)"; then fail "no --match accepted"; fi
if out="$(bash "$script" --host local --root "$r" --match 't-*' --idle-hours x 2>&1)"; then fail "--idle-hours x accepted"; fi
rm -rf "$r"
echo "ok remote-test-clones"

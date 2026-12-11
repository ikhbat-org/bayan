#!/usr/bin/env bash
# Tests scripts/ci/fixpoint-check.sh: `--compare` on given files (nothing is built): equal files pass; one differing byte
# fails naming the mode and the line; the repo root, $HOME or $TMPDIR in a file fails naming the file and line; a rooted
# `#line` file fails; today's date or __DATE__ fails, as does a date-time, but one src/ holds passes; a full run against a
# stand-in stage 1 with TMPDIR unset catches a temp path in the C. With no stage 1 in a scratch copy, the full run fails saying so.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
check="$root/scripts/ci/fixpoint-check.sh"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/fixpoint-check-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; [ -z "${2:-}" ] || echo "$2" >&2; exit 1; }
run() { HOME=/home/fixpoint-test TMPDIR=/var/fixpoint-tmp/ bash "$check" "$@" > "$tmp/out" 2>&1 && echo pass || echo fail; }

c() { printf '#line 1 "driver/main.byn"\nint a;\n%s\nint b;\n' "$1"; }
c 'int x;' > "$tmp/a.c"; cp "$tmp/a.c" "$tmp/b.c"
[ "$(run --compare safe "$tmp/a.c" "$tmp/b.c")" = pass ] || fail "equal files failed" "$(cat "$tmp/out")"

# one byte differs on line 3
c 'int y;' > "$tmp/b.c"
[ "$(run --compare debug "$tmp/a.c" "$tmp/b.c")" = fail ] || fail "a differing byte passed" "$(cat "$tmp/out")"
grep -q 'FAIL debug: .* differ at line 3$' "$tmp/out" && grep -q 'b.c: int y;' "$tmp/out" && grep -q 'a.c: int x;' "$tmp/out" \
  || fail "the difference did not name the mode, line and both sides" "$(cat "$tmp/out")"

# absolute paths: the repo root, $HOME, $TMPDIR, a rooted #line file
for p in "$root/src/driver/main.byn" /home/fixpoint-test/x /var/fixpoint-tmp/y; do
  c "char *p = \"$p\";" > "$tmp/b.c"; c "char *p = \"$p\";" > "$tmp/a.c"
  [ "$(run --compare safe "$tmp/a.c" "$tmp/b.c")" = fail ] || fail "an absolute path $p passed" "$(cat "$tmp/out")"
  grep -q "FAIL $tmp/a.c:3: holds '" "$tmp/out" || fail "the path $p was not named with file and line" "$(cat "$tmp/out")"
done
printf '#line 1 "/src/driver/main.byn"\nint a;\n' > "$tmp/a.c"; cp "$tmp/a.c" "$tmp/b.c"
[ "$(run --compare safe "$tmp/a.c" "$tmp/b.c")" = fail ] || fail "a rooted #line passed" "$(cat "$tmp/out")"
grep -q "FAIL $tmp/a.c:1: a #line names a rooted file" "$tmp/out" || fail "the rooted #line was not named" "$(cat "$tmp/out")"

# timestamps: today's date, __DATE__
for s in "$(date +%Y-%m-%d) 10:00" __DATE__; do
  c "char *t = \"$s\";" > "$tmp/a.c"; cp "$tmp/a.c" "$tmp/b.c"
  [ "$(run --compare safe "$tmp/a.c" "$tmp/b.c")" = fail ] || fail "a timestamp $s passed" "$(cat "$tmp/out")"
  grep -q "FAIL $tmp/a.c:3: holds '" "$tmp/out" || fail "the timestamp $s was not named with file and line" "$(cat "$tmp/out")"
done

# a date-time that is not today's still fails; one src/ holds passes, as does today's date when src/ quotes it (BYN5006's
# revision date on its day); the scratch copy below has its own src/
mkdir -p "$tmp/repo/scripts/ci" "$tmp/repo/src"; cp "$check" "$tmp/repo/scripts/ci/"
c 'char *t = "2001-02-03T04:05:06Z";' > "$tmp/a.c"; cp "$tmp/a.c" "$tmp/b.c"
[ "$(run --compare safe "$tmp/a.c" "$tmp/b.c")" = fail ] || fail "a date-time passed" "$(cat "$tmp/out")"
grep -q "FAIL $tmp/a.c:3: holds '2001-02-03T04:05'" "$tmp/out" || fail "the date-time was not named" "$(cat "$tmp/out")"
printf 'let t = "2001-02-03T04:05:06Z"\n// Revision 0028 (%s)\n' "$(date +%Y-%m-%d)" > "$tmp/repo/src/x.byn"
[ "$(cd "$tmp" && HOME=/home/fixpoint-test bash "$tmp/repo/scripts/ci/fixpoint-check.sh" --compare safe "$tmp/a.c" "$tmp/b.c" > "$tmp/out" 2>&1 && echo pass)" = pass ] \
  || fail "a date-time src/ holds failed" "$(cat "$tmp/out")"
c "char *t = \"Revision 0028 ($(date +%Y-%m-%d))\";" > "$tmp/a.c"; cp "$tmp/a.c" "$tmp/b.c"
[ "$(cd "$tmp" && HOME=/home/fixpoint-test bash "$tmp/repo/scripts/ci/fixpoint-check.sh" --compare safe "$tmp/a.c" "$tmp/b.c" > "$tmp/out" 2>&1 && echo pass)" = pass ] \
  || fail "today's date quoted in src/ failed" "$(cat "$tmp/out")"
# a dated note in src/ does not cover a build stamp of the same day: the text around the date differs
printf '/// measured on wp1 (shard 1/12, %s), not a revision\n' "$(date +%Y-%m-%d)" > "$tmp/repo/src/x.byn"
c "char *t = \"$(date +%Y-%m-%d)\";" > "$tmp/a.c"; cp "$tmp/a.c" "$tmp/b.c"
[ "$(cd "$tmp" && HOME=/home/fixpoint-test bash "$tmp/repo/scripts/ci/fixpoint-check.sh" --compare safe "$tmp/a.c" "$tmp/b.c" > "$tmp/out" 2>&1 && echo pass || echo fail)" = fail ] \
  || fail "a build stamp passed because a src/ comment holds the same date" "$(cat "$tmp/out")"
grep -q "FAIL $tmp/a.c:3: holds '$(date +%Y-%m-%d)'" "$tmp/out" || fail "the build stamp was not named" "$(cat "$tmp/out")"
rm -rf "$tmp/repo/src"

# a full run against a stand-in stage 1 that writes its temp dir into the C: with TMPDIR unset the run sets one under the
# repo, so the leak is caught (with TMPDIR unset the scan had no temp-dir needle on Linux)
mkdir -p "$tmp/full/scripts/ci" "$tmp/full/tmp/bootstrap-check"; cp "$check" "$tmp/full/scripts/ci/"
printf '#!/bin/sh\nfor a in "$@"; do [ "$p" != -o ] || cp "$0" "$a"; p=$a; done\ncase " $* " in (*" --emit-c "*) printf %s "int x; char *t = \\"${TMPDIR:-/tmp}/bayan-1\\";\\n" ;; esac\n' \
  > "$tmp/full/tmp/bootstrap-check/bayan"; chmod +x "$tmp/full/tmp/bootstrap-check/bayan"
(cd "$tmp" && env -u TMPDIR HOME=/home/fixpoint-test bash "$tmp/full/scripts/ci/fixpoint-check.sh" > "$tmp/out" 2>&1) && fail "a temp path in the C passed with TMPDIR unset" "$(cat "$tmp/out")"
grep -q "holds '$tmp/full'" "$tmp/out" || fail "the leaked temp path was not named" "$(cat "$tmp/out")"

# no stage 1: a scratch copy of the script, with no tmp/bootstrap-check/
mkdir -p "$tmp/repo/scripts/ci"; cp "$check" "$tmp/repo/scripts/ci/"
check="$tmp/repo/scripts/ci/fixpoint-check.sh"
[ "$(run)" = fail ] || fail "a missing stage 1 passed" "$(cat "$tmp/out")"
grep -q 'FAIL no stage 1 at tmp/bootstrap-check/bayan; run scripts/ci/bootstrap-check.sh first' "$tmp/out" \
  || fail "a missing stage 1 was not named" "$(cat "$tmp/out")"
[ ! -e "$tmp/repo/tmp/fixpoint-check" ] || fail "a missing stage 1 still wrote tmp/fixpoint-check/"
echo "fixpoint-check.test: ok"

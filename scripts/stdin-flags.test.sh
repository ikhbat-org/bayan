#!/usr/bin/env bash
# Spec 027 T109, R11: a program that reads stdin with `Io.stdin.readLine(max:)` from a spawned fiber (the suspending read:
# poll(2) on fd 0, never O_NONBLOCK on fds 0-2) leaves fd 0's file status flags (fcntl F_GETFL) as it found them: read
# before and after the program on the same open file description, for a pipe and, where `script` (util-linux) gives a
# pty, a terminal. A C helper reads the flags; its `set` mode turns O_NONBLOCK on, to show the check sees a change.
# BAYAN_EXE: the self-hosted driver; unset, scripts/bootstrap-build.sh builds one into tmp/ (minutes: the `slow` group of
# scripts/ci/script-tests.sh). bash 3.2; Linux and macOS.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/stdin-flags"; rm -rf "$t"; mkdir -p "$t/prog"
bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ]; then
  bayan="$(bash scripts/bootstrap-build.sh --out "$t/driver")" || fail "cannot build the driver (scripts/bootstrap-build.sh)"
fi

cat > "$t/flags.c" <<'C'
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
int main(int argc, char** argv) {
    int f = fcntl(0, F_GETFL);
    if (f < 0) return 2;
    if (argc > 1 && strcmp(argv[1], "set") == 0) return fcntl(0, F_SETFL, f | O_NONBLOCK) < 0 ? 2 : 0;
    /* Only the flags F_SETFL can change: macOS also reports a kernel bit (0x10000) that any write to the pty's shared
       open file description sets, this helper's own printf included. */
    printf("%d\n", f & (O_ACCMODE | O_NONBLOCK | O_APPEND | O_ASYNC));
    return 0;
}
C
cc -o "$t/flags" "$t/flags.c" || fail "cannot build the flags helper"

cat > "$t/prog/main.byn" <<'B'
void reader(i64 n) {
    for i in 0..n {
        let line = Io.stdin.readLine(max: 64) catch {
            print("read failed")
            return
        }
        if line is null {
            print("end")
            return
        }
        let string s = line.trustUnchecked() because "the test's own input"
        print($"got {s}")
    }
}

i32 main(ReadOnlySpan<string> args) {
    scope {
        spawn reader(i64.parse(args[0]) catch 0)
    }
    return 0
}
B
"$bayan" build -o "$t/prog/reader" "$t/prog/main.byn" > "$t/build.log" 2>&1 || fail "cannot build the reader; log: $t/build.log"

# A pipe: before, the program (it reads both lines and the end), after; all on one pipe.
out="$(printf 'one\ntwo\n' | { "$t/flags"; "$t/prog/reader" 3; "$t/flags"; })"
set -- $(printf '%s\n' "$out" | grep -E '^[0-9]+$')
[ $# = 2 ] || fail "pipe: expected two flag lines, got: $out"
[ "$1" = "$2" ] || fail "pipe: fd 0 flags $1 before, $2 after"
grep -q '^got two$' <<<"$(printf '%s\n' "$out")" || fail "pipe: the reader did not read: $out"
grep -q '^end$' <<<"$(printf '%s\n' "$out")" || fail "pipe: the reader did not see the end: $out"
# The check itself: a helper that sets O_NONBLOCK in between is seen.
out="$(printf '' | { "$t/flags"; "$t/flags" set; "$t/flags"; })"
set -- $out
[ "$1" != "$2" ] || fail "pipe: the check missed O_NONBLOCK set between the reads"
echo "pipe: ok"

# A terminal, through script(1)'s pty. util-linux: script -qec CMD FILE; BSD/macOS: script -q FILE CMD...
cmd="'$t/flags'; '$t/prog/reader' 1; '$t/flags'"
if script -qec true /dev/null > /dev/null 2>&1; then
  out="$( (sleep 1; printf 'tty line\n'; sleep 1) | script -qec "$cmd" /dev/null 2>&1 | tr -d '\r')" || true
elif script -q /dev/null true > /dev/null 2>&1; then
  out="$( (sleep 1; printf 'tty line\n'; sleep 1) | script -q /dev/null sh -c "$cmd" 2>&1 | tr -d '\r')" || true
else
  echo "pty: skipped (no script(1))"; echo "stdin-flags: ok"; exit 0
fi
set -- $(printf '%s\n' "$out" | grep -E '^[0-9]+$')
[ $# = 2 ] || fail "pty: expected two flag lines, got: $out"
[ "$1" = "$2" ] || fail "pty: fd 0 flags $1 before, $2 after"
grep -q '^got tty line$' <<<"$(printf '%s\n' "$out")" || fail "pty: the reader did not read: $out"
echo "pty: ok"
echo "stdin-flags: ok"

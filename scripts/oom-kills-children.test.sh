#!/usr/bin/env bash
# Spec 027 T125, R10, R12c: running out of memory kills every running child before the process aborts. The run/ golden
# harness cannot cap a case's memory, so this is a script test (the T125 task line says so): the program starts a child
# that opens the program's stdout through /proc and becomes `sleep 30`, then appends to a list until an allocation
# fails under `ulimit -v`. It must panic `out of memory` and abort (134), and the pipe its stdout is must reach its end
# within 10 s, which a child that outlived the abort would prevent. Linux only (/proc, `ulimit -v`); elsewhere it skips.
# BAYAN_EXE: the self-hosted driver; unset, scripts/bootstrap-build.sh builds one into tmp/ (minutes: the `slow` group of
# scripts/ci/script-tests.sh). bash 3.2.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
cd "$root"
fail() { echo "FAIL $1"; exit 1; }
[ "$(uname -s)" = Linux ] || { echo "oom-kills-children: skipped (Linux only)"; exit 0; }
t="$root/tmp/oom-kills-children"; rm -rf "$t"; mkdir -p "$t/prog"
bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ]; then
  bayan="$(bash scripts/bootstrap-build.sh --out "$t/driver")" || fail "cannot build the driver (scripts/bootstrap-build.sh)"
fi

cat > "$t/prog/main.byn" <<'B'
void main() {
    let child = Io.start("sh", args: ["-c", "exec 3>/proc/$PPID/fd/1; echo ready; exec sleep 30"]) catch {
        print("start failed")
        return
    }
    let output = child.takeStdout() ?? return
    let line = output.readLine(max: 32) catch {
        print("read failed")
        return
    }
    print(line is null ? "no line" : "the child is ready")
    var blocks = List<List<i64>>()
    while true {
        var block = List<i64>()
        for i in 0..131072 {
            block.append(i)
        }
        blocks.append(move block)
    }
}
B
"$bayan" build -o "$t/prog/oom" "$t/prog/main.byn" > "$t/build.log" 2>&1 || fail "cannot build the program; log: $t/build.log"

start=$(date +%s)
# The shell's own "Aborted" line goes to /dev/null with the group's stderr; the program's is in $t/stderr.
code=$( { ( ulimit -v 524288; exec "$t/prog/oom" ) 2> "$t/stderr" | cat > "$t/stdout"; echo "${PIPESTATUS[0]}"; } 2> /dev/null )
took=$(( $(date +%s) - start ))
grep -q '^the child is ready$' "$t/stdout" || fail "the child never got ready: $(head -3 "$t/stdout")"
grep -q '^panic: out of memory' "$t/stderr" || fail "no out-of-memory panic: $(head -3 "$t/stderr")"
[ "$code" = 134 ] || fail "exit $code, not 134"
[ "$took" -lt 10 ] || fail "the program's stdout stayed open ${took}s: the child outlived the abort"
echo "oom-kills-children: ok (${took}s)"

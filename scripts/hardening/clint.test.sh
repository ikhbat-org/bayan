#!/usr/bin/env bash
# Self-test for Plan 020 step 9 (`tools/clint.byn`): verifies clean emitted C passes and injected violations fail.
# usage: BAYAN_EXE=<driver> bash scripts/hardening/clint.test.sh
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
export LC_ALL=C

bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ]; then
  bayan="$root/tmp/clint-test-bayan"
  cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w bootstrap/bayan.c bootstrap/bayan-rt.c -lm -o "$bayan"
fi

work="$root/tmp/clint-test"
rm -rf "$work"
mkdir -p "$work/prog" "$work/bad" "$work/clean"

# 1. Clean emitted C from a real Bayan program passes with 0 findings.
cat > "$work/prog/main.byn" <<'EOF'
void main() uses console {
    let xs = [1, 2, 3]
    print($"{xs[0] + xs[1]}")
}
EOF
"$bayan" build --emit-c --mode safe "$work/prog/main.byn" > "$work/clean/main.c"
out="$(BAYAN_EXE="$bayan" bash scripts/bayan-tool.sh clint "$work/clean/main.c")"
echo "$out" | grep -q "1 file(s), 0 finding(s)" || { echo "FAIL clean emitted C: $out"; exit 1; }

# 2. String literals and comments containing denylisted tokens produce 0 false positives.
cat > "$work/clean/strings.c" <<'EOF'
#include "bayan-rt.h"
#line 1 "strings.byn"
static const char* msg = "strcpy(a, b) gets(x) abort() system(y)";
/* alloca(16) __builtin_unreachable() */
// popen("sh", "r")
void f(void) { (void)msg; }
EOF
out="$(BAYAN_EXE="$bayan" bash scripts/bayan-tool.sh clint "$work/clean/strings.c")"
echo "$out" | grep -q "1 file(s), 0 finding(s)" || { echo "FAIL strings/comments false positive: $out"; exit 1; }

# 3. Each rule catches injected violations and exits 1.
cat > "$work/bad/violations.c" <<'EOF'
#include "bayan-rt.h"
#line generated
#line 0 "bad.byn"
void f(char* d, const char* s) {
    strcpy(d, s);
    void* p = alloca(8);
    (void)p;
    abort();
    __builtin_unreachable();
}
EOF
set +e
bad_out="$(BAYAN_EXE="$bayan" bash scripts/bayan-tool.sh clint "$work/bad/violations.c")"
rc=$?
set -e
[ "$rc" -eq 1 ] || { echo "FAIL expected exit 1 for violations, got $rc: $bad_out"; exit 1; }
for rule in "\[line-directive\]" "\[denylist\]" "\[bounds-form\]" "\[overflow-form\]"; do
  echo "$bad_out" | grep -qE "$rule" || { echo "FAIL missing rule $rule in: $bad_out"; exit 1; }
done

rm -rf "$work"
echo "clint.test: ok (clean emitted C, string/comment exemption, 4 violation rules)"

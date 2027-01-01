#!/usr/bin/env bash
# Smoke test for Spec 040 Phase 0-1 eval/extract tooling:
#   - `tools/eval/bayan-extract.byn` unit tests + end-to-end `holes`, `repairs`, `prose`, decontamination & share cap
#   - `tools/llm-eval.byn` unit tests + `--surface prose` + `--mode plain` / `--mode oracle` option checks
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
work="$root/tmp/eval-smoke"
rm -rf "$work"
mkdir -p "$work/corpus/lib/demo" "$work/corpus/src/internal" "$work/corpus/evals/llm/tasks/t1"
bayan="${BAYAN_EXE:-}"
if [ -z "$bayan" ] && [ -x "$root/tmp/hosts-build/bayan-stage1" ]; then
  bayan="$root/tmp/hosts-build/bayan-stage1"
elif [ -z "$bayan" ] && [ -x "$root/tmp/bayan" ]; then
  bayan="$root/tmp/bayan"
elif [ -z "$bayan" ]; then
  bayan="$work/bayan"
  cc -std=c11 -O2 -DBYN_NDEBUG -fwrapv -ffp-contract=off -w "$root/bootstrap/bayan.c" "$root/bootstrap/bayan-rt.c" -lm -o "$bayan"
fi

# 1. Unit tests inside both Bayan tools
"$bayan" test "$root/tools/eval/bayan-extract.byn"
"$bayan" test "$root/tools/llm-eval.byn"

# 2. Fixture corpus for bayan-extract (clean user module + compiler module + excluded evals/llm file)
cat > "$work/corpus/lib/demo/math.byn" <<'EOF'
i64 doubleVal(i64 x) {
    return x * 2
}

void main() {
    print($"{doubleVal(4)}")
}
EOF

cat > "$work/corpus/src/internal/comp.byn" <<'EOF'
i64 helperVal(i64 x) {
    return x + 1
}

void main() {
    print($"{helperVal(1)}")
}
EOF

cat > "$work/corpus/evals/llm/tasks/t1/solution.byn" <<'EOF'
i64 leaked(i64 x) {
    return x + 99
}

void main() {
    print($"{leaked(1)}")
}
EOF

# 3. Extract --mode holes
out_holes="$work/holes.jsonl"
summary_holes="$("$bayan" run "$root/tools/eval/bayan-extract.byn" -- --mode holes --root "$work/corpus" --out "$out_holes" --bayan "$bayan" --max-compiler-share 0.20)"
echo "holes: $summary_holes"
grep -q "extracted=1" <<<"$summary_holes"
grep -q "excluded=1" <<<"$summary_holes"
grep -q "capped_compiler=1" <<<"$summary_holes"
grep -q '"mode": "holes"' "$out_holes"
grep -q 'BYN2365' "$out_holes"
if grep -q 'evals/llm' "$out_holes"; then
  echo "FAIL: evals/llm leaked into holes.jsonl" >&2
  exit 1
fi

# 4. Extract --mode repairs
out_repairs="$work/repairs.jsonl"
summary_repairs="$("$bayan" run "$root/tools/eval/bayan-extract.byn" -- --mode repairs --root "$work/corpus" --out "$out_repairs" --bayan "$bayan" --max-compiler-share 0.20)"
echo "repairs: $summary_repairs"
grep -q "extracted=1" <<<"$summary_repairs"
grep -q '"expectedCode": "BYN1801"' "$out_repairs"
grep -q 'BYN1801' "$out_repairs"

# 5. Pre-1.0 --mode prose / --surface prose exit 2 cleanly
set +e
prose_out="$("$bayan" run "$root/tools/eval/bayan-extract.byn" -- --mode prose --root "$work/corpus" --out "$work/prose.jsonl" 2>&1)"
prose_rc=$?
set -e
[ "$prose_rc" -eq 2 ] || { echo "FAIL: expected exit 2 for bayan-extract --mode prose, got $prose_rc" >&2; exit 1; }
grep -q "post-1.0" <<<"$prose_out"

set +e
eval_prose="$("$bayan" run "$root/tools/llm-eval.byn" -- run "$root/evals/llm/tasks" --model "cat" --machine test --surface prose 2>&1)"
eval_prose_rc=$?
set -e
[ "$eval_prose_rc" -eq 2 ] || { echo "FAIL: expected exit 2 for llm-eval --surface prose, got $eval_prose_rc" >&2; exit 1; }
grep -q "post-1.0" <<<"$eval_prose"

rm -rf "$work"
echo "PASS eval-smoke"

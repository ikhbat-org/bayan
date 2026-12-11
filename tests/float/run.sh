#!/bin/sh
# F1 float oracles, one command (docs/float.md "How to run"). Report-only: no CI job runs it yet.
#   sh tests/float/run.sh [--update-known]
# Env: BAYAN    the bayan to test (default: scripts/pinned-bayan.sh); its runtime is the engine under test
#      ORACLE_ZIG  a zig that contains ziglang/zig PR 37793 (default: tmp/zig/zig when present); unset = Zig skipped
#      SEED, N64, N32  random stream (default 1, 200000, 100000)
#      ENGINE   unset: the bayan's runtime is the engine. `preview`: the F2 engine before the F3 swap: check.byn's C
#               (`build --emit-c`) is compiled against the working tree's runtime with its float entry points renamed to
#               tests/float/engine/preview.c; the literals step (the compiler's own literals) is skipped. CC: the C compiler.
# Steps: corpus + rejection + long inputs + random bits through tools/float/check.byn; literals vs tryParse
# (literals.sh); the Zig oracle when a zig is there; the same check under LC_NUMERIC=de_DE.UTF-8 when installed (its diffs
# join the same comparison). A step that exits badly, fails to build or writes no fresh log exits 2, naming the step.
# Full logs go to tmp/float/. Every diff line is compared with tests/float/known/diffs.txt: a new one exits 1
# (a regression or an unlogged finding), a missing one is printed as fixed. --update-known rewrites that file.
set -u
LC_ALL=C; export LC_ALL
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root" || exit 2
out="$root/tmp/float"; mkdir -p "$out"
bayan="${BAYAN:-$(bash scripts/pinned-bayan.sh)}" || exit 2
seed="${SEED:-1}"; n64="${N64:-200000}"; n32="${N32:-100000}"
zig="${ORACLE_ZIG:-}"; [ -z "$zig" ] && [ -x "$root/tmp/zig/zig" ] && zig="$root/tmp/zig/zig"

sh tests/float/gen-corpus.sh --long "$out" || exit 2
engine="${ENGINE:-}"
case "$engine" in
  "") "$bayan" build -o "$out/check" tools/float/check.byn > "$out/build.log" 2>&1 \
        || { echo "run.sh: check.byn failed to build; $out/build.log" >&2; exit 2; } ;;
  preview)
    case "$(uname -s)" in Linux) libs="-lm -ldl -lpthread" ;; MINGW*|MSYS*|CYGWIN*) libs="-lshell32" ;; *) libs="-lm" ;; esac
    rm -f "$out/check"
    { "$bayan" build --emit-c tools/float/check.byn > "$out/check.c" \
      && ${CC:-cc} -std=c11 -fwrapv -ffp-contract=off -w -O2 -DBYN_NDEBUG -I runtime \
        -Dbyn_w_f64=byn_preview_w_f64 -Dbyn_w_f32=byn_preview_w_f32 -Dbyn_float_parse=byn_preview_float_parse -c "$out/check.c" -o "$out/check.o" \
      && ${CC:-cc} -std=c11 -fwrapv -ffp-contract=off -w -O2 -DBYN_NDEBUG -I runtime "$out/check.o" tests/float/engine/preview.c \
        runtime/bayan-rt.c -o "$out/check" $libs; } > "$out/build.log" 2>&1 \
      || { echo "run.sh: check.byn (preview) failed to build; $out/build.log" >&2; exit 2; } ;;
  *) echo "run.sh: ENGINE is unset or preview, not '$engine'" >&2; exit 2 ;;
esac

die() { echo "run.sh: step $1 failed: $2" >&2; exit 2; }

check() { # $1 = log name, rest = check options; exit 0 (no diffs) and 1 (diffs) are normal, a missing fresh log is not
  name=$1; shift
  rm -f "$out/$name.log" "$out/$name.out"
  "$out/check" --corpus tests/float/corpus/curated.tsv --corpus tests/float/corpus/generated.tsv --corpus "$out/long.tsv" \
    --reject tests/float/corpus/reject.in --random-f64 "$n64" --random-f32 "$n32" --seed "$seed" --log "$out/$name.log" "$@" \
    > "$out/$name.out" 2>&1
  rc=$?
  [ "$rc" -le 1 ] || die "$name" "check exited $rc; $out/$name.out"
  [ -f "$out/$name.log" ] || die "$name" "no log written; $out/$name.out"
  echo "== $name"; grep -E '^[a-z-]+: [0-9]+ diffs' "$out/$name.out"
}

rm -f "$out/check.log" "$out/literals.out" "$out/literals.byn"
check check
if [ "$engine" = preview ]; then
  echo "== literals: skipped (ENGINE=preview: the compiler's literals use its own runtime until F3)"
else
  BAYAN="$bayan" sh tests/float/literals.sh "$out" tests/float/corpus/curated.tsv tests/float/corpus/generated.tsv > "$out/literals.out" 2>&1 \
    || die literals "literals.sh exited non-zero; $out/literals.out"
  tail -n 1 "$out/literals.out" | grep -Eq '^literal: [0-9]+ diffs / [0-9]+ checks$' || die literals "no result line; $out/literals.out"
  echo "== literals"; tail -n 1 "$out/literals.out"
  grep '^literal ' "$out/literals.out" | sed 's/^literal /literal\t/' >> "$out/check.log"
fi

if [ -n "$zig" ]; then
  echo "== zig $("$zig" version)"
  rm -f "$out/oracle" "$out/zig.tsv" "$out/zig.log" "$out/zig.out"
  "$zig" build-exe -O ReleaseSafe -lc tests/float/oracle/oracle.zig -femit-bin="$out/oracle" > "$out/zig-build.log" 2>&1 \
    || die zig "build failed; $out/zig-build.log"
  ORACLE_MODE=gen ORACLE_SEED="$seed" ORACLE_N64="$n64" ORACLE_N32="$n32" "$out/oracle" > "$out/zig.tsv" || die zig "oracle gen failed"
  cat tests/float/corpus/curated.tsv tests/float/corpus/generated.tsv | cut -f1,2 | ORACLE_MODE=parse "$out/oracle" >> "$out/zig.tsv" \
    || die zig "oracle parse failed"
  "$out/check" --zig "$out/zig.tsv" --log "$out/zig.log" > "$out/zig.out" 2>&1
  rc=$?
  [ "$rc" -le 1 ] || die zig "check exited $rc; $out/zig.out"
  [ -f "$out/zig.log" ] || die zig "no log written; $out/zig.out"
  grep -E '^[a-z-]+: [0-9]+ diffs' "$out/zig.out"
  cat "$out/zig.log" >> "$out/check.log"
else
  echo "== zig: skipped (no ORACLE_ZIG and no tmp/zig/zig)"
fi

if locale -a 2>/dev/null | grep -qi '^de_DE\.utf-\?8$'; then
  LC_ALL= LC_NUMERIC=de_DE.UTF-8 check locale-de
  cat "$out/locale-de.log" >> "$out/check.log"
else
  echo "== locale-de: skipped (de_DE.UTF-8 is not installed here)"
fi

sort -u "$out/check.log" > "$out/diffs.txt"
if [ "${1:-}" = "--update-known" ]; then
  cp "$out/diffs.txt" tests/float/known/diffs.txt; echo "known: $(wc -l < tests/float/known/diffs.txt) lines written"; exit 0
fi
new=$(comm -23 "$out/diffs.txt" tests/float/known/diffs.txt | wc -l | tr -d ' ')
gone=$(comm -13 "$out/diffs.txt" tests/float/known/diffs.txt | wc -l | tr -d ' ')
echo "known: $(wc -l < tests/float/known/diffs.txt | tr -d ' '); new: $new; fixed: $gone (logs: tmp/float/)"
[ "$new" = 0 ] || { comm -23 "$out/diffs.txt" tests/float/known/diffs.txt | head -n 5; exit 1; }
exit 0

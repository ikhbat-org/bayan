#!/usr/bin/env bash
# `--split-c` phase 1 measurement (design docs/design/2026-12-19-per-module-c-cache.md): builds stage 1 from this commit, then
# times `build --package src src/driver` cold, after a one-line body edit in `lexer`, and after one in `semantics`, whole TU
# vs `--split-c`, each in its own empty cache. Run on a test host: scripts/hosts/run.sh ... script scripts/bench/split-c-measure.sh
set -u
root=$(pwd)
bash scripts/bootstrap-build.sh --cache --out tmp/split-measure-build > tmp/split-measure-build.log 2>&1 \
  || { tail -5 tmp/split-measure-build.log; exit 1; }
s1=$root/tmp/split-measure-build/bayan-stage1
w=$root/tmp/split-measure
rm -rf "$w"; mkdir -p "$w"
secs() { local a b; a=$(date +%s.%N); "$@" > "$w/last.log" 2>&1 || { tail -5 "$w/last.log"; echo FAILED; }; b=$(date +%s.%N); echo "$b - $a" | bc; }
for split in whole split; do
  flag=(); [ $split = split ] && flag=(--split-c -v)
  rm -rf "$w/src"; cp -r src "$w/src"
  export BAYAN_CACHE=$w/cache-$split
  cold=$(secs "$s1" build "${flag[@]}" --mode safe --package "$w/src" -o "$w/bayan-$split" "$w/src/driver")
  objs1=$(grep -a 'objects:' "$w/last.log" || true)
  sed -i '127s/0x7F/0x7E/' "$w/src/lexer/dump.byn"
  lex=$(secs "$s1" build "${flag[@]}" --mode safe --package "$w/src" -o "$w/bayan-$split" "$w/src/driver")
  objs2=$(grep -a 'objects:' "$w/last.log" || true)
  sed -i '1452s/0x7F/0x7E/' "$w/src/semantics/compile.byn"
  sem=$(secs "$s1" build "${flag[@]}" --mode safe --package "$w/src" -o "$w/bayan-$split" "$w/src/driver")
  objs3=$(grep -a 'objects:' "$w/last.log" || true)
  echo "measure $split cold=${cold}s lexer-edit=${lex}s semantics-edit=${sem}s | $objs1 | $objs2 | $objs3"
  ls -la "$w/bayan-$split" | awk '{print "measure size", $5}'
done
# the split-built compiler emits what the whole-built one does
"$w/bayan-whole" build --emit-c --mode safe tests/cases/run/arc-share-drop.byn > "$w/a.c" 2>&1
"$w/bayan-split" build --emit-c --mode safe tests/cases/run/arc-share-drop.byn > "$w/b.c" 2>&1
cmp -s "$w/a.c" "$w/b.c" && echo "measure emit-c same" || echo "measure emit-c DIFFERS"
rm -rf "$w"

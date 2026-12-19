#!/usr/bin/env bash
# One-off measurement for docs/design/2026-12-19-test-time-budget.md: stage 1 of this commit, then
# `bayan test tests/cases --jobs J --only run/ --only emit-c/ --only diag/` cold (fresh BAYAN_SCRATCH_DIR, the host zig cache) and warm,
# with BAYAN_TEST_TIMINGS, J the first argument (default 8); then single-program probes (cc -O2/-O0, link, spawn). Outputs in tmp/tb-*.
set -u
TB_JOBS=${1:-8}
cd "$(git rev-parse --show-toplevel)" || exit 2
bash scripts/bootstrap-build.sh --cache --out tmp/tb-build > tmp/tb-build.log 2>&1 || { grep -aE "error|BYN" tmp/tb-build/stage1.log | head -20; exit 1; }
exe=$PWD/tmp/tb-build/bayan-stage1
export BAYAN_EXE=$exe
echo "host: $(nproc) cpus; zig $(zig version 2>&1); cc: $(cc --version 2>&1 | head -1); lld: $(command -v ld.lld) mold: $(command -v mold)"
echo "BAYAN_CC=${BAYAN_CC:-} ZIG_GLOBAL_CACHE_DIR=${ZIG_GLOBAL_CACHE_DIR:-} BAYAN_CACHE=${BAYAN_CACHE:-} XDG_CACHE_HOME=${XDG_CACHE_HOME:-}"
ms() { echo $(( ($(date +%s%N) - $1) / 1000000 )); }
for mode in cold warm; do
  if [ $mode = cold ]; then rm -rf tmp/tb-scratch tmp/tb-zig; fi
  mkdir -p tmp/tb-scratch tmp/tb-zig
  rm -rf tmp/tb-$mode.tsv tmp/tb-$mode.tsv.d
  s=$(date +%s%N)
  BAYAN_SCRATCH_DIR=$PWD/tmp/tb-scratch BAYAN_TEST_TIMINGS=$PWD/tmp/tb-$mode.tsv BAYAN_TEST_PROGRESS=1 setsid -w \
    "$exe" test tests/cases --jobs "${TB_JOBS:-8}" --only run/ --only emit-c/ --only diag/ > tmp/tb-$mode.log 2>&1
  echo "$mode rc=$? wall_ms=$(ms "$s") lines=$(wc -l < tmp/tb-$mode.tsv)"
  grep -a 'golden: run start' tmp/tb-$mode.log | head -1
  grep -aE '[0-9]+ passed' tmp/tb-$mode.log | tail -1
done
# untimed warm run: the overhead of the instrumentation itself
s=$(date +%s%N)
BAYAN_SCRATCH_DIR=$PWD/tmp/tb-scratch setsid -w "$exe" test tests/cases --jobs "${TB_JOBS:-8}" --only run/ --only emit-c/ --only diag/ > tmp/tb-plain.log 2>&1
echo "warm-untimed wall_ms=$(ms "$s")"
# probes on one program
p=tmp/tb-probe; rm -rf $p; mkdir -p $p
"$exe" build --emit-c tests/cases/run/hello.byn > $p/main.c 2>/dev/null || "$exe" build --emit-c "$(ls tests/cases/run/*.byn | head -1)" > $p/main.c
rt=$(ls tmp/tb-scratch/bayan-scratch/cache/*/runtime/*/bayan-rt.o tmp/tb-scratch/bayan-scratch/cache/runtime/*/bayan-rt.o 2>/dev/null | head -1)
echo "probe: main.c $(wc -l < $p/main.c) lines, rt=$rt"
cp runtime/bayan-rt.h $p/
for o in -O2 -O0; do
  for z in fresh; do
    rm -rf $p/zc; s=$(date +%s%N)
    ZIG_GLOBAL_CACHE_DIR=$PWD/$p/zc ZIG_LOCAL_CACHE_DIR=$PWD/$p/zc zig cc -mcpu=baseline -std=c11 -fwrapv -ffp-contract=off -w $o -I $p -c $p/main.c -o $p/main.o
    echo "probe zig cc $o -c: $(ms "$s") ms"
  done
done
for o in -O2 -O0; do
  s=$(date +%s%N); cc -std=c11 -fwrapv -ffp-contract=off -w $o -I $p -c $p/main.c -o $p/main-cc.o; echo "probe cc $o -c: $(ms "$s") ms"
done
if [ -n "$rt" ]; then
  rm -rf $p/zc; s=$(date +%s%N); ZIG_GLOBAL_CACHE_DIR=$PWD/$p/zc ZIG_LOCAL_CACHE_DIR=$PWD/$p/zc zig cc -mcpu=baseline $p/main.o "$rt" -o $p/prog -lm; echo "probe zig link (fresh cache): $(ms "$s") ms"
  s=$(date +%s%N); ZIG_GLOBAL_CACHE_DIR=$PWD/$p/zc ZIG_LOCAL_CACHE_DIR=$PWD/$p/zc zig cc -mcpu=baseline $p/main.o "$rt" -o $p/prog2 -lm; echo "probe zig link (warm cache): $(ms "$s") ms"
  s=$(date +%s%N); cc $p/main-cc.o "$rt" -o $p/prog3 -lm 2>&1 | head -2; echo "probe cc(bfd) link: $(ms "$s") ms"
  [ -n "$(command -v ld.lld)" ] && { s=$(date +%s%N); cc -fuse-ld=lld $p/main-cc.o "$rt" -o $p/prog4 -lm; echo "probe cc lld link: $(ms "$s") ms"; }
  [ -n "$(command -v mold)" ] && { s=$(date +%s%N); cc -fuse-ld=mold $p/main-cc.o "$rt" -o $p/prog5 -lm; echo "probe cc mold link: $(ms "$s") ms"; }
fi
s=$(date +%s%N); for i in $(seq 20); do "$exe" --version > /dev/null; done; echo "spawn: bayan --version x20: $(ms "$s") ms"
s=$(date +%s%N); for i in $(seq 20); do /bin/true; done; echo "spawn: /bin/true x20: $(ms "$s") ms"
[ -x $p/prog ] && { s=$(date +%s%N); for i in $(seq 20); do $p/prog > /dev/null; done; echo "spawn: program x20: $(ms "$s") ms"; }
for mode in cold warm; do
  f=tmp/tb-$mode.tsv; echo "== $mode: per phase (bayan cc link run total; cases; misses)"
  awk -F'\t' '{b[$8]+=$2;c[$8]+=$3;l[$8]+=$4;r[$8]+=$5;t[$8]+=$7;n[$8]++; if($6=="n")m[$8]++} END{for(k in n) printf "%s bayan=%d cc=%d link=%d run=%d total=%d n=%d miss=%d\n",k,b[k],c[k],l[k],r[k],t[k],n[k],m[k]}' $f
  echo "-- by kind (run phase): kind n total bayan cc link run"
  awk -F'\t' '$8=="run"{split($1,a,"/");k=a[1];n[k]++;t[k]+=$7;b[k]+=$2;c[k]+=$3;l[k]+=$4;r[k]+=$5} END{for(k in n) printf "%s %d %d %d %d %d %d\n",k,n[k],t[k],b[k],c[k],l[k],r[k]}' $f
  echo "-- percentiles of total ms (run phase): p50 p90 p99 max"
  awk -F'\t' '$8=="run"{print $7}' $f | sort -n | awk '{a[NR]=$1} END{printf "%d %d %d %d\n",a[int(NR*.5)],a[int(NR*.9)],a[int(NR*.99)],a[NR]}'
  echo "-- 20 slowest"; sort -t$'\t' -k7,7nr $f | head -20
done
cp tmp/tb-cold.tsv tmp/tb-warm.tsv tmp/tb-cold.log tmp/tb-warm.log ~/code/.hosts/ 2>/dev/null
du -sh tmp/tb-scratch tmp/tb-zig 2>/dev/null
echo done

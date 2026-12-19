#!/usr/bin/env bash
# Times the golden emit-c cases of one class under each program build mode (script step of run.sh; one fresh scratch dir per mode).
# usage: speed-probe.sh <class> <flags>...   (each flags value with _ for spaces: --mode_fast, --mode_debug, --mode_fast_--split-c)
set -u
class=$1; shift
[ -x tmp/hosts-build/bayan-stage1 ] || bash scripts/bootstrap-build.sh --cache --out tmp/hosts-build > tmp/hosts-build.log 2>&1 || { tail -5 tmp/hosts-build.log; exit 1; }
export BAYAN_EXE=$PWD/tmp/hosts-build/bayan-stage1; exe=$BAYAN_EXE
for flags in "$@"; do
  s=$(mktemp -d "$PWD/tmp/probe.XXXXXX")
  t0=$(date +%s)
  BAYAN_NO_SHARED_CACHE=1 BAYAN_SCRATCH_DIR=$s BAYAN_GOLDEN_PROGRAM_BUILD="${flags//_/ }" "$exe" test tests/cases --jobs 4 --only "emit-c/$class" > "$s/log" 2>&1
  t1=$(date +%s)
  echo "probe: [$flags] $class total $((t1 - t0))s rc=$?"; tail -3 "$s/log"
  ls "$s/bayan-scratch/golden-programs" | head -3
done

#!/usr/bin/env bash
# Times `bayan test tests/cases --only run/` at a few --jobs counts (design 2026-12-19-fiber-test-runner.md).
# Run through: scripts/hosts/run.sh --host wp1 --clone fibtest script docs/design/assets/2026-12-19-fiber-test-runner/time-jobs.sh [jobs...]
set -u
bash scripts/bootstrap-build.sh --cache --out tmp/hosts-build > tmp/fib-build.log 2>&1 || { tail -5 tmp/fib-build.log; exit 1; }
export BAYAN_EXE=$PWD/tmp/hosts-build/bayan-stage1 BAYAN_TEST_PROGRESS=1
echo "cpus $(nproc) cases $(ls tests/cases/run | sed 's/\..*//' | sort -u | wc -l)"
for j in ${*:-${FIB_JOBS:-3 6}}; do
  rm -rf tmp/cache tmp/golden-* 2>/dev/null
  t0=$(date +%s.%N)
  # GNU time when the host has it (bayan-test01 has not): the peak RSS and CPU columns are then missing
  tm=(); [ -x /usr/bin/time ] && tm=(/usr/bin/time -f "maxrss_kb %M user %U sys %S")
  "${tm[@]}" "$BAYAN_EXE" test tests/cases --only run/ --jobs "$j" > tmp/fib-$j.log \
    2> >(s=$(date +%s); while IFS= read -r l; do echo "+$(( $(date +%s) - s ))s $l"; done > tmp/fib-$j.err)
  t1=$(date +%s.%N); sleep 1
  echo "jobs $j wall $(awk "BEGIN{printf \"%.1fs\", $t1 - $t0}") $(grep -a maxrss_kb tmp/fib-$j.err) | $(grep -aE 'passed' tmp/fib-$j.log | tail -1)"
  grep -aE 'golden: (prebuild start|run start)' tmp/fib-$j.err | head -3
  grep -aE 'golden: [0-9]+/[0-9]+ done' tmp/fib-$j.err | tail -1
done

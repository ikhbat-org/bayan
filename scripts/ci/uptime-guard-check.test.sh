#!/usr/bin/env bash
# Tests scripts/ci/uptime-guard-check.sh on fixture C files under tmp/: the repo's runtime passes; a fixture with the three
# platform definitions and the guarded byn_uptime_now passes; a definition outside a platform guard, a second one, a missing
# platform, byn_uptime_now under another guard, a platform body reading another clock (CLOCK_MONOTONIC, mach_absolute_time,
# QueryPerformanceCounter) or none each fail naming the line; a missing file exits 2.
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { echo "FAIL $1"; exit 1; }
t="$root/tmp/uptime-guard-check-test"; rm -rf "$t"; mkdir -p "$t"
chk="$root/scripts/ci/uptime-guard-check.sh"
expect() { # name exit text file: the output must hold text unless it is empty
  rc=0; out="$(bash "$chk" "$4" 2>&1)" || rc=$?
  [ "$rc" = "$2" ] || fail "$1: exit $rc, wanted $2: $out"
  [ -z "$3" ] || grep -qF -- "$3" <<<"$out" || fail "$1: no '$3' in: $out"
}
good() {
  cat > "$t/rt.c" <<'C'
#if defined(__linux__)
static int64_t byn_uptime_os(void) {
    struct timespec ts;
    clock_gettime(CLOCK_BOOTTIME, &ts);
    return ts.tv_sec;
}
#elif defined(__APPLE__)
static int64_t byn_uptime_os(void) {
    return (int64_t)mach_continuous_time();
}
#elif defined(_WIN32)
static int64_t byn_uptime_os(void) {
    void* f = GetProcAddress(m, "QueryInterruptTimePrecise");
    return 0;
}
#endif

#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)
int64_t byn_uptime_now(void) {
    return byn_uptime_os();
}
#endif
int64_t byn_now(void) {
    clock_gettime(CLOCK_MONOTONIC, &ts);
}
C
}
edit() { sed -i.bak "$1" "$t/rt.c"; rm "$t/rt.c.bak"; }

expect "the repo's runtime" 0 "uptime-guard-check: ok" "$root/runtime/bayan-rt.c"
good; expect "the fixture" 0 "uptime-guard-check: ok" "$t/rt.c"
good; edit 's/^#elif defined(__APPLE__)$/#else/'
expect "outside a platform guard" 1 "8: byn_uptime_os defined under \"#else\" (line 7), not a platform guard" "$t/rt.c"
good; edit 's/^#elif defined(_WIN32)$/#elif defined(__linux__)/'
expect "a second definition" 1 "12: a second byn_uptime_os under __linux__" "$t/rt.c"
expect "a missing platform" 1 "no byn_uptime_os under defined(_WIN32)" "$t/rt.c"
good; edit 's/^#if defined(__linux__) || defined(__APPLE__) || defined(_WIN32)$/#if 1/'
expect "byn_uptime_now under another guard" 1 "19: byn_uptime_now defined under \"#if 1\" (line 18), not the three-platform guard" "$t/rt.c"
good; edit 's/CLOCK_BOOTTIME/CLOCK_MONOTONIC/'
expect "Linux reads CLOCK_MONOTONIC" 1 "4: byn_uptime_os under __linux__ reads CLOCK_MONOTONIC, not CLOCK_BOOTTIME" "$t/rt.c"
grep -qF "2: byn_uptime_os under __linux__ does not read CLOCK_BOOTTIME" <<<"$out" || fail "the body without its clock is not named: $out"
good; edit 's/mach_continuous_time/mach_absolute_time/'
expect "Apple reads mach_absolute_time" 1 "9: byn_uptime_os under __APPLE__ reads mach_absolute_time, not mach_continuous_time" "$t/rt.c"
good; edit 's/"QueryInterruptTimePrecise"/"QueryInterruptTimePrecise"); QueryPerformanceCounter(\&c/'
expect "Windows also reads QueryPerformanceCounter" 1 "13: byn_uptime_os under _WIN32 reads QueryPerformanceCounter, not QueryInterruptTimePrecise" "$t/rt.c"
expect "a missing file" 2 "no $t/none.c" "$t/none.c"
rm -rf "$t"
echo "uptime-guard-check.test: ok"

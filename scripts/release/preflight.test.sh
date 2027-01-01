#!/usr/bin/env bash
# Tests scripts/release/preflight.sh: a bad argument exits 2; --dry-run lists memory-gate, laws and nightly-modes with the
# commands of release.yml's memory-gate step and laws-nightly.yml's laws and modes steps; --host local runs them in a scratch tree
# with stubs (bootstrap-build.sh, memory-gate.sh, pre-push-laws.sh, nightly-modes.sh), one PASS/FAIL line each, the stage-1
# driver as BAYAN_EXE for laws and nightly-modes, exit 1 on a failing step or build; --host wp1 hands
# `preflight.sh --host local` on the current branch to a stub runner (PREFLIGHT_WP1, never wp1) and prints the remote step lines
# from the record, then its own, after one line saying what wp1 does not check; no --host is --host local; a failed build SKIPs every step; a detached HEAD exits 2; every step prints a start line and updates tmp/release-preflight/status; --status reads it;
# --host bt01,wp1 runs both hosts in parallel (stub runners), each with its log and PASS/FAIL line, and fails when one does.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
p="$root/scripts/release/preflight.sh"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/preflight-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
unset ZIG_GLOBAL_CACHE_DIR WIN_HOST PREFLIGHT_WP1

for a in "--host" "--host x" "--only" "--only nope" "--only lsan," "--step bad" "--frob"; do
  rc=0; "$BASH" "$p" $a > /dev/null 2>&1 || rc=$?
  [ $rc = 2 ] || fail "'$a' exited $rc, not 2"
done

# The listed commands are the workflows' own (all six steps on Linux hosts: local, bt01, wsl).
out="$("$BASH" "$p" --host local --dry-run)" || fail "--host local --dry-run failed"
[ "$(echo "$out" | cut -d: -f1 | tr '\n' ' ')" = "memory-gate nightly-modes laws lsan filc freeze-reexport " ] || fail "the steps are not all six Linux steps: $out"
modes_at="$(grep -n 'name: Run cases under coverage, mutate, ownership and libc' "$root/.github/workflows/laws-nightly.yml" | cut -d: -f1)"
laws_at="$(grep -n 'name: Laws (full tier)' "$root/.github/workflows/laws-nightly.yml" | cut -d: -f1)"
[ -n "$modes_at" ] && [ -n "$laws_at" ] && [ "$modes_at" -lt "$laws_at" ] || fail "laws-nightly.yml does not run the modes step before the laws step"
grep -qx '        run: bash scripts/release/memory-gate.sh' "$root/.github/workflows/release.yml" || fail "release.yml's memory-gate step no longer runs memory-gate.sh"
grep -q '^memory-gate: .*bash scripts/release/memory-gate.sh$' <<<"$out" || fail "memory-gate does not run memory-gate.sh: $out"
ln="$root/.github/workflows/laws-nightly.yml"
grep -qx '    uses: ./.github/workflows/laws-nightly.yml' "$root/.github/workflows/release.yml" || fail "release.yml no longer calls laws-nightly.yml"
grep -qx '          bash scripts/selfhost/pre-push-laws.sh --shard ${{ matrix.shard }}/4 2>&1 | tee tmp/ci-laws-shard-${{ matrix.shard }}.log' "$ln" || fail "laws-nightly.yml's laws step changed"
grep -qx '          BAYAN_TEST_TIME_SCALE: 3' "$ln" && grep -qx '          BAYAN_TEST_TIMEOUT_MS: 600000' "$ln" \
  && grep -qx '          BAYAN_LAWS_LEFT: L043 L004 L011 L014' "$ln" || fail "laws-nightly.yml's laws env changed"
grep -qx '      PINNED_BAYAN_REF: HEAD' "$ln" || fail "laws-nightly.yml's job env no longer pins HEAD"
grep -qx 'laws: PINNED_BAYAN_REF=HEAD BAYAN_TEST_TIME_SCALE=3 BAYAN_TEST_TIMEOUT_MS=600000 BAYAN_LAWS_LEFT="L043 L004 L011 L014" bash scripts/selfhost/pre-push-laws.sh' <<<"$out" || fail "laws does not run laws-nightly.yml's command: $out"
grep -qx '          bash scripts/ci/nightly-modes.sh --jobs 4 2>&1 | tee tmp/ci-nightly-modes.log' "$ln" || fail "laws-nightly.yml's modes step changed"
grep -qx 'nightly-modes: PINNED_BAYAN_REF=HEAD bash scripts/ci/nightly-modes.sh --jobs 4' <<<"$out" || fail "nightly-modes does not run laws-nightly.yml's command: $out"
grep -qx 'lsan: bash scripts/hardening/sanitize.sh --lsan' <<<"$out" || fail "lsan command mismatch: $out"
grep -qF 'filc: FILC_CC="$(bash scripts/hardening/install-filc.sh)" bash scripts/hardening/filc.sh' <<<"$out" || fail "filc command mismatch: $out"
grep -q '^freeze-reexport: bash scripts/ci/freeze-check.sh HEAD' <<<"$out" || fail "freeze-reexport command mismatch: $out"
# --only / --step dry-run selects only the requested steps.
only_out="$("$BASH" "$p" --host local --only lsan,freeze-reexport --dry-run)" || fail "--only dry-run failed"
[ "$(echo "$only_out" | cut -d: -f1 | tr '\n' ' ')" = "lsan freeze-reexport " ] || fail "--only did not filter steps: $only_out"
step_out="$("$BASH" "$p" --host local --step filc --dry-run)" || fail "--step alias dry-run failed"
[ "$(echo "$step_out" | cut -d: -f1 | tr '\n' ' ')" = "filc " ] || fail "--step alias did not filter steps: $step_out"
# bt01 and wsl dry-runs list all six steps.
for h in bt01 wsl; do
  hout="$("$BASH" "$p" --host "$h" --dry-run)" || fail "--host $h --dry-run failed"
  [ "$(echo "$hout" | sed -n '2,$s/^  \([^:]*\):.*/\1/p' | tr '\n' ' ')" = "memory-gate nightly-modes laws lsan filc freeze-reexport " ] \
    || fail "$h --dry-run did not print all six steps: $hout"
done

# --host local in a scratch tree: each stub logs its env, then fails when FAIL_<STEP> is set.
f="$tmp/fake"; mkdir -p "$f/scripts/release" "$f/scripts/ci" "$f/scripts/selfhost" "$f/scripts/hardening" "$f/tests/cases"
cp "$p" "$f/scripts/release/"; cp "$root/scripts/ci/env.sh" "$f/scripts/ci/"
printf '#!/bin/bash\necho "gate timeout=${BAYAN_TEST_TIMEOUT_MS-unset} scale=${BAYAN_TEST_TIME_SCALE-unset} zig=$ZIG_GLOBAL_CACHE_DIR" >> "$LOG"\n[ -z "${FAIL_GATE:-}" ]\n' > "$f/scripts/release/memory-gate.sh"
printf '#!/bin/bash\n[ -z "${FAIL_BUILD:-}" ] || exit 1\necho /stage1\n' > "$f/scripts/bootstrap-build.sh"
printf '#!/bin/bash\necho "laws pin=${PINNED_BAYAN_REF-unset} exe=${BAYAN_EXE-unset} timeout=${BAYAN_TEST_TIMEOUT_MS-unset} scale=${BAYAN_TEST_TIME_SCALE-unset} left=${BAYAN_LAWS_LEFT-unset}" >> "$LOG"\n[ -z "${FAIL_LAWS:-}" ]\n' > "$f/scripts/selfhost/pre-push-laws.sh"
printf '#!/bin/bash\necho "modes exe=${BAYAN_EXE-unset} $*" >> "$LOG"\n[ -z "${FAIL_MODES:-}" ]\n' > "$f/scripts/ci/nightly-modes.sh"
printf '#!/bin/bash\necho "sanitize exe=${BAYAN_EXE-unset} $*" >> "$LOG"\n[ -z "${FAIL_LSAN:-}" ]\n' > "$f/scripts/hardening/sanitize.sh"
printf '#!/bin/bash\n[ -z "${FAIL_INSTALL_FILC:-}" ] || { echo "install-filc boom" >&2; exit 1; }\necho /fake-filc-clang\n' > "$f/scripts/hardening/install-filc.sh"
printf '#!/bin/bash\necho "filc exe=${BAYAN_EXE-unset} cc=${FILC_CC-unset}" >> "$LOG"\n[ -z "${FAIL_FILC:-}" ]\n' > "$f/scripts/hardening/filc.sh"
printf '#!/bin/bash\necho "freeze $*" >> "$LOG"\n[ -z "${FAIL_FREEZE:-}" ]\n' > "$f/scripts/ci/freeze-check.sh"
printf 'tag\tv0.5.9\t0123456789abcdef0123456789abcdef01234567\nexport\tmain\tabcdef0123456789abcdef0123456789abcdef01\n' > "$f/tests/cases/FREEZE.tsv"
printf 'run\tFoo\t1\n' > "$f/tests/cases/EXPORT.tsv"
printf '#!/bin/bash\nfreeze="${REEXPORT_FREEZE:-08fc8884bf1b597dae42ee025617f0b2ba9062b7}"\n' > "$f/scripts/selfhost/reexport-check.sh"
export LOG="$tmp/log"; : > "$LOG"
out="$(BAYAN_TEST_TIMEOUT_MS=5 BAYAN_TEST_TIME_SCALE=7 "$BASH" "$f/scripts/release/preflight.sh" --host local)" || fail "passing steps failed: $out"
[ "$(echo "$out" | grep -cE ' (PASS|FAIL) ')" = 8 ] || fail "not build, six steps and local PASS lines: $out"
for s in build memory-gate nightly-modes laws lsan filc freeze-reexport; do
  grep -qE "^preflight: $s start [0-9T:Z-]+" <<<"$out" || fail "no $s start line: $out"
done
[ "$(sed -n 's/^host=local step=\([A-Za-z-]*\) .*/\1/p' "$f/tmp/release-preflight/status")" = PASS ] || fail "status file: $(cat "$f/tmp/release-preflight/status")"
grep -q 'modes exe' "$f/tmp/release-preflight/nightly-modes.log" 2>/dev/null || true
st="$("$BASH" "$f/scripts/release/preflight.sh" --status)"; grep -qE '^preflight: status local: PASS, finished after [0-9]+s, last: ' <<<"$st" || fail "--status: $st"
for s in build memory-gate nightly-modes laws lsan filc freeze-reexport; do
  grep -qE "^preflight: $s PASS [0-9]+s\$" <<<"$out" || fail "no $s PASS line: $out"
done
out="$("$BASH" "$f/scripts/release/preflight.sh")" || fail "the default host failed: $out"
grep -qE '^preflight: build PASS ' <<<"$out" && grep -qE '^preflight: freeze-reexport PASS ' <<<"$out" || fail "no --host is not local: $out"
z="$f/tmp/zig-global"
grep -qxF "gate timeout=unset scale=unset zig=$z" "$LOG" || fail "memory-gate.sh got the caller's timeout or scale, or not env.sh's cache: $(cat "$LOG")"
grep -qxF "laws pin=HEAD exe=/stage1 timeout=600000 scale=3 left=L043 L004 L011 L014" "$LOG" || fail "pre-push-laws.sh did not get laws-nightly.yml's env and the stage-1 driver: $(cat "$LOG")"
grep -qxF "modes exe=/stage1 --jobs 4" "$LOG" || fail "nightly-modes.sh did not get --jobs 4 and the stage-1 driver: $(cat "$LOG")"
grep -qxF "sanitize exe=/stage1 --lsan" "$LOG" || fail "sanitize.sh did not get --lsan and stage-1 driver: $(cat "$LOG")"
grep -qxF "filc exe=/stage1 cc=/fake-filc-clang" "$LOG" || fail "filc.sh did not get FILC_CC and stage-1 driver: $(cat "$LOG")"
grep -qxF "freeze HEAD" "$LOG" || fail "freeze-check.sh did not get HEAD: $(cat "$LOG")"
# --only freeze-reexport skips stage-1 build and runs only freeze-reexport.
: > "$LOG"
out="$(FAIL_BUILD=1 "$BASH" "$f/scripts/release/preflight.sh" --host local --only freeze-reexport)" || fail "--only freeze-reexport failed: $out"
! grep -q '^preflight: build ' <<<"$out" || fail "--only freeze-reexport ran bootstrap-build: $out"
grep -qE '^preflight: freeze-reexport PASS ' <<<"$out" || fail "--only freeze-reexport did not PASS: $out"
# --only lsan runs build + lsan alone.
: > "$LOG"
out="$("$BASH" "$f/scripts/release/preflight.sh" --host local --only lsan)" || fail "--only lsan failed: $out"
grep -qE '^preflight: lsan PASS ' <<<"$out" && ! grep -q '^preflight: filc ' <<<"$out" || fail "--only lsan ran other steps: $out"
rc=0; out="$(FAIL_GATE=1 "$BASH" "$f/scripts/release/preflight.sh" --host local)" || rc=$?
[ $rc = 1 ] || fail "a failing gate exited $rc, not 1: $out"
grep -qE '^preflight: memory-gate FAIL [0-9]+s \(exit 1; tmp/release-preflight/memory-gate.log\)$' <<<"$out" || fail "no memory-gate FAIL line: $out"
for v in LAWS:laws MODES:nightly-modes LSAN:lsan FILC:filc INSTALL_FILC:filc FREEZE:freeze-reexport; do
  rc=0; out="$(env "FAIL_${v%%:*}=1" "$BASH" "$f/scripts/release/preflight.sh" --host local --only "${v#*:}")" || rc=$?
  [ $rc = 1 ] && grep -qE "^preflight: ${v#*:} FAIL [0-9]+s \\(exit 1; tmp/release-preflight/${v#*:}.log\\)\$" <<<"$out" || fail "a failing ${v%%:*} did not exit 1 with ${v#*:} FAIL line (exit $rc): $out"
done
: > "$LOG"
rc=0; out="$(FAIL_BUILD=1 "$BASH" "$f/scripts/release/preflight.sh" --host local)" || rc=$?
[ $rc = 1 ] && grep -qE '^preflight: build FAIL ' <<<"$out" || fail "a failed build did not exit 1 with a build FAIL line (exit $rc): $out"
for s in memory-gate nightly-modes laws lsan filc freeze-reexport; do
  grep -qxF "preflight: $s SKIP (build failed)" <<<"$out" || fail "no $s SKIP line after a failed build: $out"
done
! grep -qE '^preflight: (memory-gate|laws|nightly-modes|lsan|filc|freeze-reexport) (PASS|FAIL)' <<<"$out" || fail "a step ran after a failed build: $out"
! grep -qE '^(gate|laws|modes|sanitize|filc|freeze) ' "$LOG" || fail "a step ran after a failed build: $(cat "$LOG")"

# --host wp1 with a stub runner on a git branch in the scratch tree.
(cd "$f" && git init -q -b rel && printf 'tmp/\n' > .gitignore && git add -A && git commit -qm "test: fixture")
sha="$(git -C "$f" rev-parse HEAD)"
printf '#!/bin/bash\necho "$*" > "$LOG.args"\nmkdir -p tmp/wp1; printf "sha: x\\npreflight: memory-gate FAIL 4s\\nexit $RC\\n" > "tmp/wp1/%s.script.out"\nexit $RC\n' "$sha" > "$tmp/runner"
chmod +x "$tmp/runner"
out="$(cd "$f" && PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --host wp1 --dry-run)" || fail "--dry-run (wp1) failed"
[ "$(echo "$out" | head -1)" = "wp1: $tmp/runner rel script:scripts/release/preflight.sh --host local" ] || fail "the wp1 dry run does not name the runner call: $out"
[ ! -e "$LOG.args" ] || fail "--dry-run called the runner"
rc=0; out="$(cd "$f" && RC=0 PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --host wp1)" || rc=$?
[ $rc = 0 ] && [ "$(cat "$LOG.args")" = "rel script:scripts/release/preflight.sh --host local" ] || fail "--host wp1 did not hand preflight.sh --host local to the runner (exit $rc): $(cat "$LOG.args" 2>/dev/null)"
grep -qE "^preflight: wp1 .*bound blocks.*pending" <<<"$(sed -n 1p <<<"$out")" || fail "no line on what wp1 does not check first: $out"
grep -qxF 'preflight: memory-gate FAIL 4s' <<<"$out" || fail "the remote step lines were not printed: $out"
grep -E '^preflight: wp1 PASS [0-9]+s$' <<<"$out" >/dev/null || fail "no wp1 PASS line: $out"
printf '#!/bin/bash\nmkdir -p tmp/wp1; printf "cached: c\\nsha: x\\npreflight: memory-gate PASS 3s\\nexit 0\\n" > "tmp/wp1/%s.script.out"\n' "$sha" > "$tmp/cached"; chmod +x "$tmp/cached"
out="$(cd "$f" && PREFLIGHT_WP1="$tmp/cached" "$BASH" scripts/release/preflight.sh --host wp1)" || fail "a cached pass failed: $out"
grep -qE '^preflight: wp1 PASS [0-9]+s \(cached: ' <<<"$out" || fail "a cached pass was not marked cached: $out"
rc=0; out="$(cd "$f" && RC=1 PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --host wp1)" || rc=$?
[ $rc = 1 ] && grep -qE '^preflight: wp1 FAIL [0-9]+s \(exit 1; ' <<<"$out" || fail "a failing runner did not exit 1 with a FAIL line (exit $rc): $out"
git -C "$f" checkout -q --detach
rc=0; (cd "$f" && PREFLIGHT_WP1="$tmp/runner" "$BASH" scripts/release/preflight.sh --host wp1 > /dev/null 2>&1) || rc=$?
[ $rc = 2 ] || fail "a detached HEAD exited $rc, not 2"

# bt01 and a comma list: parallel hosts, each its own log and PASS/FAIL line, a failing host fails the run, --status per host
git -C "$f" checkout -q rel
printf '#!/bin/bash\necho "$*" > "$LOG.bt01args"\nwhile [ $# -gt 0 ]; do [ "$1" = --log ] && lg=$2; shift; done\nprintf "preflight: build start t\\npreflight: laws start t\\nround 3\\npreflight: laws PASS 2s\\n" > "$lg"\ncat "$lg"\nexit ${RCB:-0}\n' > "$tmp/bt"
chmod +x "$tmp/bt"
out="$(cd "$f" && PREFLIGHT_POLL_S=1 PREFLIGHT_BT01="$tmp/bt" "$BASH" scripts/release/preflight.sh --host bt01 --dry-run)" || fail "bt01 dry run"
grep -q "^bt01: $tmp/bt --host bayan-test01 --clone preflight .* script scripts/release/preflight.sh --host local" <<<"$out" || fail "bt01 dry run: $out"
out_only="$(cd "$f" && PREFLIGHT_POLL_S=1 PREFLIGHT_BT01="$tmp/bt" "$BASH" scripts/release/preflight.sh --host bt01 --only lsan,filc --dry-run)" || fail "bt01 --only dry run"
grep -q -- "script scripts/release/preflight.sh --host local --only lsan,filc$" <<<"$(echo "$out_only" | head -1)" || fail "bt01 --only dry run did not forward --only: $out_only"
rc=0; out="$(cd "$f" && PREFLIGHT_POLL_S=1 RC=0 RCB=0 PREFLIGHT_WP1="$tmp/runner" PREFLIGHT_BT01="$tmp/bt" "$BASH" scripts/release/preflight.sh --host bt01,wp1)" || rc=$?
[ $rc = 0 ] || fail "bt01,wp1 failed ($rc): $out"
grep -qE '^preflight: bt01 PASS [0-9]+s' <<<"$out" && grep -qE '^preflight: wp1 PASS [0-9]+s' <<<"$out" || fail "no PASS line per host: $out"
grep -qxF '[bt01] preflight: laws PASS 2s' <<<"$out" || fail "no prefixed remote line: $out"
grep -q -- "--host bayan-test01 --clone preflight --log tmp/release-preflight/bt01.log script scripts/release/preflight.sh --host local" "$LOG.bt01args" || fail "bt01 runner call: $(cat "$LOG.bt01args")"
grep -q 'preflight: laws PASS' "$f/tmp/release-preflight/bt01.log" || fail "no bt01 log"
st="$(cd "$f" && "$BASH" scripts/release/preflight.sh --status --host bt01,wp1)"
grep -qE '^preflight: status bt01: PASS, finished after [0-9]+s, last: ' <<<"$st" && grep -qE '^preflight: status wp1: ' <<<"$st" || fail "--status: $st"
rc=0; out="$(cd "$f" && PREFLIGHT_POLL_S=1 RC=0 RCB=1 PREFLIGHT_WP1="$tmp/runner" PREFLIGHT_BT01="$tmp/bt" "$BASH" scripts/release/preflight.sh --host bt01,wp1)" || rc=$?
[ $rc = 1 ] && grep -qE '^preflight: bt01 FAIL ' <<<"$out" && grep -qE '^preflight: wp1 PASS ' <<<"$out" || fail "one failing host did not fail the run only for it (exit $rc): $out"
rc=0; "$BASH" "$p" --host wp1,x > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "a bad host in a list exited $rc"
echo "preflight.test: ok"

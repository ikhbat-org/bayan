#!/usr/bin/env bash
# The memory and disk release gate of docs/memory-leaks.md, run by .github/workflows/release.yml before any release
# is drafted. The VS Code extension and bayan-lsp are gated by scripts/release/editor-gate.sh, run by
# .github/workflows/editor-gate.yml on every push to dev and by release.yml before a release: no manual step.
# Every command in the doc's *Release gate* block runs here; memory-gate.test.sh fails when the two drift apart.
# Exit 0 only when all of them pass; every failing command is named.
# Steps: the bayan-lsp bound blocks; the driver's `bound: ` blocks (the spec 027 ones named: fiber stacks, child arenas and
# pipes, streaming); the T12 inputs-hash cases; the pinned-bayan cache test; the
# result-store (R22) blocks; the bayan-mcp bound (tests/tooling/mcp/bound.sh, the server built and run with BAYAN_EXE: 2,000
# requests under its peak RSS bound); the golden runner bound.
# BAYAN_EXE  the self-hosted driver the golden runner bound runs; unset, the gate builds src/driver with the pinned bayan
#            (PINNED_BAYAN_REF, default HEAD: the commit being released) into tmp/memory-gate/.
# The golden runner bound samples shard 1/12 of tests/cases (BAYAN_GOLDEN_BOUND_SHARD) with a 30 minute BAYAN_TEST_TIMEOUT_MS:
# a hosted runner took 889 s for one twelfth of the tree at --jobs 3 (ci.yml, osx-arm64 golden 11/12), so the full tree needs
# about 3 hours there, and the 10 minutes it had ended it (release dry run 44688158908). Decision 2026-11-20 (Fable for the
# owner): the release gate samples one shard, laws-nightly.yml samples the full tree every night.
#   --full   samples the full tree, with the caller's BAYAN_TEST_TIMEOUT_MS (required: the run takes hours).
set -uo pipefail
# R13 (spec 020): a release never reuses a test result and records nothing; an inherited `on` is overridden.
export BAYAN_RESULT_CACHE=off

bound_shard=1/12; bound_ms=1800000
case "${1:-}" in
  '') ;;
  --full) bound_shard=""; bound_ms="${BAYAN_TEST_TIMEOUT_MS:-}"
    [ -n "$bound_ms" ] || { echo "memory-gate: --full needs BAYAN_TEST_TIMEOUT_MS (the full tree takes hours)" >&2; exit 2; } ;;
  *) echo "memory-gate: unexpected argument '$1' (--full)" >&2; exit 2 ;;
esac

cd "$(dirname "${BASH_SOURCE[0]}")/../.."
# Preflight: fail fast if pinned zig or C compiler is missing before building or running the 30-minute gate.
if [ "${MEMORY_GATE_NO_PREFLIGHT:-0}" != 1 ] && [ -f scripts/hosts/env-check.sh ]; then
  bash scripts/hosts/env-check.sh --zig --cc >&2 || exit 2
fi
# One zig cache for every case, as scripts/test.sh: unset, the driver puts it under each case's BAYAN_CACHE and the shard
# rebuilds libc and compiler_rt per case (release dry run 46162921184: the ubuntu bound hit 1790 s of its 1800 s).
. scripts/ci/env.sh
failed=()
mkdir -p tmp/memory-gate; log="$(mktemp tmp/memory-gate/out.XXXXXX)"
trap 'rm -f "$log"' EXIT
run() { echo "memory-gate: $*" >&2; "$@" | tee "$log" || failed+=("$*"); }

if [ -z "${BAYAN_EXE:-}" ]; then
  BAYAN_EXE="$PWD/tmp/memory-gate/bayan"
  echo "memory-gate: building src/driver into $BAYAN_EXE" >&2
  bash scripts/release/build-driver.sh "$BAYAN_EXE" || failed+=("build of src/driver for BAYAN_EXE")
fi
export BAYAN_EXE # the golden runner bound reads the driver path from it

run "$BAYAN_EXE" test --package editors/language-server/src editors/language-server/src/bounds
# The bayan-lsp bound blocks are pending only on Windows; anywhere else pending, or none passing, means they did not run.
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) ;;
  *) if grep -qE '(^|[^0-9])[1-9][0-9]* pending' "$log"; then failed+=("bayan-lsp bound blocks reported pending")
     elif grep -qE '(^|[^0-9])0 passed' "$log"; then failed+=("bayan-lsp bound blocks did not run (none passed)"); fi ;;
esac
run "$BAYAN_EXE" test -v --package src src/driver --only 'bound: '
# The bound blocks of src/driver/bounds.byn are pending only on Windows; anywhere else none passing means they did not run.
# Spec 027 R14 (T132): the fiber, child and streaming bounds must each have passed (`-v` lists every passing block as
# `  ◆ driver: <title>`, painted when FORCE_COLOR is set), so a renamed, removed or pending one fails the gate.
spec027_bounds=(
  "bound: 10,000 spawns under limit: 8 stay under 10 MB"
  "bound: a child streaming 100 MB through read(to:) stays under 10 MB"
  "bound: a child streaming 100 MB through readLine stays under 10 MB"
  "bound: stdin streamed through main stays under 10 MB"
  "bound: 10,000 .compute spawns under limit: 8 stay under 32 MB"
  "bound: 100 MB through a channel from a compute child stays under 32 MB"
  "bound: Mutex, AsyncMutex and Arc churn stays under 16 MB"
)
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) ;;
  *) if grep -qE '(^|[^0-9])0 passed' "$log"; then failed+=("the bound: blocks did not run (none passed)"); fi
     for t in "${spec027_bounds[@]}"; do
       grep -qxF "  ◆ driver: $t" <<<"$(sed $'s/\033\\[[0-9;]*m//g' "$log")" || failed+=("the spec 027 bound did not pass: $t")
     done ;;
esac
run "$BAYAN_EXE" test tests/cases --only cli/SelfhostDefaultT12Tests/TheInputsHashDoesNotFollowLinks
# The selector also selects TheInputsHashDoesNotFollowLinks-2 (`--only` matches by substring): both cases must have passed
# on Unix; on Windows `-2` has `os: macos linux` (symlinks), so it reports 1 passed and 1 pending (skipped).
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*)
    if ! grep -qE '(^|[^0-9])2 passed' "$log" && ! { grep -qE '(^|[^0-9])1 passed' "$log" && grep -qE '(^|[^0-9])1 (pending|skipped)' "$log"; }; then
      failed+=("the T12 inputs-hash cases did not pass")
    fi ;;
  *) grep -qE '(^|[^0-9])2 passed' "$log" || failed+=("the T12 inputs-hash cases did not both pass") ;;
esac
run bash scripts/pinned-bayan.test.sh
run "$BAYAN_EXE" test tools/selfhost/result-cache.byn --only '(R22)'
# The four result-store bound blocks of spec 020 run on every host: fewer than four passing means one did not run.
grep -qE '(^|[^0-9])4 passed' "$log" || failed+=("the result-store (R22) blocks did not all pass")
# The bayan-mcp bound builds the server with BAYAN_EXE and runs it; a non-zero exit is named by run (failed+=).
run bash tests/tooling/mcp/bound.sh
run bash scripts/hardening/sanitize.sh --leak-shapes
run env BAYAN_GOLDEN_BOUND_SHARD="$bound_shard" BAYAN_TEST_TIMEOUT_MS="$bound_ms" "$BAYAN_EXE" test --package src src/driver --only 'a run over tests/cases keeps the runner and each worker under 15 MB and leaves no scratch directory'
# The block is pending only on Windows (no sh or ps); anywhere else pending, or a title that selects nothing, means it did
# not run, which must not pass. A block that ran and failed is named once, by run.
case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) ;;
  *)
    if grep -qF '(pending)' "$log"; then failed+=("the golden runner bound reported pending")
    elif grep -qE '(^|[^0-9])[1-9][0-9]* failed' "$log"; then :
    elif ! grep -qE '(^|[^0-9])1 passed' "$log"; then failed+=("the golden runner bound did not run (no test matched)")
    fi ;;
esac

if [ ${#failed[@]} -gt 0 ]; then
  printf 'memory-gate: FAILED: %s\n' "${failed[@]}" >&2
  exit 1
fi
echo "memory-gate: PASS"

#!/usr/bin/env bash
# The ci job's script tests, one list for .github/workflows/ci.yml and for the run before a push, so the two cannot drift.
#   bash scripts/ci/script-tests.sh [unix] [fast] [slow] [docs] [quick] [no-repo|only-repo]   (no group: unix and docs; quick: both without the slow evals, for pre-push; `list`/`list-quick` print the files)
# unix: fast and slow, a local run; ci.yml splits it into the other-parts job (fast) and the slow job (R17: no job past 45 min);
# docs: the Linux job. Each test runs under the bash running this script, so
# `/bin/bash scripts/ci/script-tests.sh` on macOS is the macOS job's bash 3.2. Every test runs; exit 1 names the failures.
# no-repo / only-repo (spec 020 T13c) filter the groups' files, a run or a list, by `repo`: no-repo drops them and skips the
# `dev` check below, so the run reads no .git of the checkout; only-repo keeps only them. Both together are a usage error.
set -uo pipefail
cd "$(dirname "$0")/../.."
unix=(scripts/ci/bash32-parse.test.sh scripts/ci/changes.test.sh scripts/ci/install-zig.test.sh scripts/ci/install-dotnet.test.sh
  scripts/ci/sdk-patch-check.test.sh scripts/ci/known-failures.test.sh scripts/ci/script-tests.test.sh scripts/ci/pre-push.test.sh scripts/ci/pre-merge.test.sh scripts/ci/contract-diff-check.test.sh scripts/ci/pre-commit.test.sh scripts/ci/open-dev-pr.test.sh
  scripts/ci/golden-commit-check.test.sh scripts/ci/freeze-check.test.sh scripts/ci/bootstrap-fresh.test.sh scripts/ci/inventory-check.test.sh scripts/ci/bootstrap-check.test.sh scripts/ci/ddc.test.sh
  scripts/ci/fixpoint-check.test.sh scripts/ci/env.test.sh scripts/ci/result-cache-bar.test.sh scripts/ci/result-cache-nightly.test.sh scripts/ci/result-cache-nightly-steps.test.sh scripts/ci/api-index-check.test.sh scripts/ci/printer-boundary-check.test.sh scripts/ci/libc-inventory-check.test.sh scripts/ci/runtime-libc-audit.test.sh
  scripts/ci/uptime-guard-check.test.sh scripts/ci/check-authors.test.sh scripts/hosts/hosts.test.sh
  scripts/dist.test.sh tests/tooling/mcp/replay.test.sh scripts/agents/land-queue.test.sh scripts/agents/alloc-id.test.sh
  scripts/release/package.test.sh scripts/release/docs-pdf.test.sh scripts/release/audit-gate.test.sh scripts/release/memory-gate.test.sh scripts/release/peak-rss.test.sh scripts/release/selfhost-rss.test.sh scripts/release/preflight.test.sh scripts/release/editor-gate.test.sh
  scripts/release/glibc-check.test.sh scripts/release/refuse-draft.test.sh scripts/release/release-workflow.test.sh scripts/release/ship.test.sh scripts/bayan-tool.test.sh
  scripts/parity/run.test.sh scripts/test.test.sh scripts/bootstrap-build.test.sh scripts/bootstrap-build-cache.test.sh scripts/test-need-driver.test.sh scripts/pinned-bayan.test.sh scripts/selfhost/gen-driver-files.test.sh
  scripts/ci/std-test-files.test.sh scripts/ci/std-source.test.sh scripts/selfhost/land-export.test.sh scripts/selfhost/reexport-check.test.sh scripts/selfhost/pre-push-laws.test.sh
  scripts/selfhost/freeze-csharp.test.sh tests/float/run.test.sh tests/float/literals.test.sh scripts/release/version.test.sh
  scripts/ci/diagnostic-codes.test.sh scripts/ci/diagnostic-codes-dup.test.sh scripts/ci/diagnostic-map.test.sh scripts/ci/std-naming-lints.test.sh scripts/ci/selfhost-path-dirname-root-panic.test.sh
  scripts/ci/windows-paths.test.sh scripts/ci/nightly-modes.test.sh scripts/ci/nightly-alert.test.sh scripts/ci/laws-green-for-tree.test.sh scripts/ci/release-gates-green-for-tree.test.sh
  scripts/quality/coverage.test.sh scripts/hardening/sanitize.test.sh scripts/hardening/fuzz-gate.test.sh
  scripts/quality/converters.test.sh scripts/ci/input-blobs.test.sh
  scripts/dotnet-env.test.sh scripts/ci/llm-eval-smoke.test.sh
  scripts/sabk/record-encodings.test.sh scripts/sabk/record-macho.test.sh scripts/sabk/record-skip.test.sh tools/fuzz/region-gen-check.test.sh)
slow=(scripts/evals/llm-eval.test.sh scripts/evals/llm-sandbox.test.sh scripts/sabk/sabk.test.sh scripts/stdin-flags.test.sh scripts/oom-kills-children.test.sh)  # minutes each or builds the driver: CI only, not before a push
docs=(scripts/release/set-version.test.sh scripts/release/cut.test.sh scripts/docs/*.test.sh scripts/docs/check.sh)
# The tests that read the checkout's own .git (spec 020 T13c, class 2 decision (d)): they run scripts/pinned-bayan.sh, a git
# command on the checkout (or on a scratch repo under tmp/ without GIT_CEILING_DIRECTORIES), or a script that does. Each is
# also in unix, slow or docs; scripts/test.sh runs them in its uncached repo part. Reasons: 020-undeclared-classes.md.
repo=(scripts/ci/bash32-parse.test.sh scripts/ci/script-tests.test.sh scripts/ci/pre-commit.test.sh scripts/ci/open-dev-pr.test.sh
  scripts/ci/bootstrap-fresh.test.sh scripts/ci/bootstrap-check.test.sh scripts/ci/ddc.test.sh scripts/ci/result-cache-bar.test.sh
  scripts/dist.test.sh scripts/release/preflight.test.sh scripts/release/release-workflow.test.sh scripts/bayan-tool.test.sh
  scripts/parity/run.test.sh scripts/test.test.sh scripts/pinned-bayan.test.sh scripts/selfhost/land-export.test.sh scripts/ci/windows-paths.test.sh
  scripts/ci/input-blobs.test.sh scripts/quality/coverage.test.sh scripts/quality/converters.test.sh scripts/ci/llm-eval-smoke.test.sh
  scripts/evals/llm-eval.test.sh scripts/evals/llm-sandbox.test.sh scripts/sabk/sabk.test.sh)
groups=(); filter=""
for g in "$@"; do
  case "$g" in
    (no-repo|only-repo) [ -z "$filter" ] || [ "$filter" = "$g" ] \
      || { echo "script-tests: no-repo and only-repo exclude each other" >&2; exit 2; }
      filter=$g ;;
    (*) groups+=("$g") ;;
  esac
done
[ ${#groups[@]} -gt 0 ] || groups=(unix docs)
# filtered <file>...: kept holds the files the filter word keeps.
filtered() {
  local f r in
  kept=()
  for f in "$@"; do
    in=0; for r in ${repo[@]+"${repo[@]}"}; do [ "$r" != "$f" ] || in=1; done
    case "$filter$in" in (no-repo1|only-repo0) continue ;; esac
    kept+=("$f")
  done
}
run=()
for g in "${groups[@]}"; do
  case "$g" in
    (unix) run+=("${unix[@]}" ${slow[@]+"${slow[@]}"}) ;;  # bash 3.2 with set -u refuses an empty "${a[@]}"
    (fast) run+=("${unix[@]}") ;;
    (slow) run+=(${slow[@]+"${slow[@]}"}) ;;
    (quick) run+=("${unix[@]}" "${docs[@]}") ;;
    (docs) run+=("${docs[@]}") ;;
    (list) filtered "${unix[@]}" ${slow[@]+"${slow[@]}"} "${docs[@]}"; [ ${#kept[@]} = 0 ] || printf '%s\n' "${kept[@]}"; exit 0 ;;
    (list-quick) filtered "${unix[@]}" "${docs[@]}"; [ ${#kept[@]} = 0 ] || printf '%s\n' "${kept[@]}"; exit 0 ;;
    (*) echo "script-tests: unknown group '$g' (unix, fast, slow, docs, quick; no-repo, only-repo)" >&2; exit 2 ;;
  esac
done
filtered ${run[@]+"${run[@]}"}; run=(${kept[@]+"${kept[@]}"})
# The env every caller shares: scripts/test.sh sources the same file, so a direct run (pre-push, an offload host) gets its zig
# cache too.
. scripts/ci/env.sh
# Several tests run scripts/pinned-bayan.sh, which builds the commit PINNED_BAYAN_REF names (default `dev`). A clone with no local
# `dev` (an offload bundle of one branch, a CI checkout without PINNED_BAYAN_REF: HEAD) fails each of them with "no commit for
# 'dev'"; one line up front names the cause instead (wp1 WSL run of 026, 2026-11-29: three failures, one missing ref).
# A no-repo run holds none of those tests and skips the check, so it reads no .git (T13c).
if [ "$filter" != no-repo ] && [ -z "${PINNED_BAYAN:-}" ] && ! git rev-parse -q --verify "${PINNED_BAYAN_REF:-dev}^{commit}" > /dev/null 2>&1; then
  echo "script-tests: no commit for '${PINNED_BAYAN_REF:-dev}', which scripts/pinned-bayan.sh builds; bring a local dev branch along or set PINNED_BAYAN_REF (CI: HEAD)" >&2
  exit 2
fi
jobs="${SCRIPT_TESTS_JOBS:-4}"
case "$jobs" in (''|*[!0-9]*|0) jobs=1 ;; esac
failed=()
if [ "$jobs" -le 1 ] || [ ${#run[@]} -le 1 ]; then
  for t in ${run[@]+"${run[@]}"}; do
    echo "== $t"
    "$BASH" "$t" || failed+=("$t")
  done
else
  tmpdir="$(mktemp -d "${TMPDIR:-/tmp}/script-tests.XXXXXX")"
  pids=()
  # An interrupt kills the background tests first, then cleans up (a bare EXIT trap left them running).
  on_signal() {
    local p
    trap - INT TERM
    for p in ${pids[@]+"${pids[@]}"}; do kill "$p" 2>/dev/null; done
    wait 2>/dev/null
    rm -rf "$tmpdir"
    exit 130
  }
  trap 'rm -rf "$tmpdir"' EXIT
  trap on_signal INT TERM
  next_print=0
  flush_done() {
    local rc
    while [ "$next_print" -lt ${#run[@]} ] && [ -f "$tmpdir/$next_print.rc" ]; do
      echo "== ${run[$next_print]}"
      cat "$tmpdir/$next_print.out"
      rc="$(cat "$tmpdir/$next_print.rc")"
      [ "$rc" = 0 ] || failed+=("${run[$next_print]}")
      next_print=$((next_print + 1))
    done
  }
  reap_pids() {
    local p alive=()
    for p in ${pids[@]+"${pids[@]}"}; do
      if kill -0 "$p" 2>/dev/null; then
        alive+=("$p")
      else
        wait "$p" 2>/dev/null || true
      fi
    done
    pids=(${alive[@]+"${alive[@]}"})
  }
  i=0
  for t in "${run[@]}"; do
    while [ ${#pids[@]} -ge "$jobs" ]; do
      reap_pids
      flush_done
      [ ${#pids[@]} -lt "$jobs" ] || sleep 0.05
    done
    (
      rc=0
      "$BASH" "$t" > "$tmpdir/$i.out" 2>&1 || rc=$?
      printf '%d\n' "$rc" > "$tmpdir/$i.rc"
    ) &
    pids+=("$!")
    i=$((i + 1))
  done
  for p in ${pids[@]+"${pids[@]}"}; do
    wait "$p" 2>/dev/null || true
  done
  flush_done
fi
[ ${#failed[@]} = 0 ] && { echo "script-tests: ${#run[@]} passed (bash $BASH_VERSION)"; exit 0; }
printf 'script-tests: FAILED %s\n' "${failed[@]}"; exit 1

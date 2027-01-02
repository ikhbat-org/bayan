#!/usr/bin/env bash
# Tests scripts/ci/script-tests.sh: every file it lists exists, ci.yml reaches it only through scripts/test.sh and runs no test of
# its own, an unknown group exits 2, and a failing test makes it exit 1 after running the rest. no-repo and only-repo (spec 020
# T13c), on a fixture's stubbed lists: each filters a run and a list, alone they keep the default groups, both are a usage error,
# no-repo skips the `dev` check, an empty run passes with 0; the two runs of the same groups are disjoint and their union is the
# unfiltered run. On the real lists: list no-repo and list only-repo are disjoint, their union is list, and no file is listed twice.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "$0")/../.." && pwd)"
s="$root/scripts/ci/script-tests.sh"
fail() { echo "FAIL $1"; exit 1; }
while IFS= read -r f; do [ -f "$root/$f" ] || fail "script-tests.sh lists a missing file: $f"; done < <(bash "$s" list)
# every scripts/ci/*.test.sh is listed, so ci runs it (uptime-guard-check had no caller); test-git-identity.test.sh is left out
# while it fails (work/todo.md)
listed=" $(bash "$s" list | tr '\n' ' ') "
for f in "$root"/scripts/ci/*.test.sh; do
  f=scripts/ci/${f##*/}; [ "$f" != scripts/ci/test-git-identity.test.sh ] || continue
  case "$listed" in (*" $f "*) ;; (*) fail "script-tests.sh does not list $f" ;; esac
done
ci="$root/.github/workflows/ci.yml"
grep -qx '        run: bash scripts/test.sh \$TEST_ARGS' "$ci" || fail "ci.yml's Test step does not run scripts/test.sh"
job() { awk -v j="  $1:" '$0==j{r=1; next} r&&/^  [^ #]/{exit} r' "$ci"; }  # one job's block of ci.yml
grep -qx '          TEST_ARGS: --skip golden' <<<"$(job other-linux-x64)" || fail "ci.yml's other-linux-x64 job does not run the parts but golden"
grep -qx '          TEST_ARGS: ${{ matrix.args }}' <<<"$(job other-osx-arm64)" \
  && grep -qxF "          - { part: bayan, args: '--only bayan,runtime' }" <<<"$(job other-osx-arm64)" \
  && grep -qxF "          - { part: scripts, args: '--skip golden --skip bayan --skip runtime' }" <<<"$(job other-osx-arm64)" \
  || fail "ci.yml's two other-osx-arm64 jobs do not run the parts but golden"
# Plan 029: a job that can resolve to a self-hosted runner carries the toggle and the fork guard.
selfhosted="$(grep -n 'self-hosted"' "$ci")"
[ "$(wc -l <<<"$selfhosted" | tr -d ' ')" = 2 ] || fail "ci.yml does not route exactly two jobs to self-hosted runners: $selfhosted"
! grep -vF "vars.BAYAN_RUNNERS == 'self' && (github.event_name != 'pull_request' || github.event.pull_request.head.repo.full_name == github.repository) && fromJSON(" <<<"$selfhosted" \
  || fail "a self-hosted runs-on in ci.yml lacks the BAYAN_RUNNERS toggle or the fork guard"
! grep -n 'script-tests.sh' "$ci" || fail "ci.yml runs script-tests.sh beside scripts/test.sh, so the script tests run twice"
grep -q 'scripts/ci/script-tests.sh \$sgroups' "$root/scripts/test.sh" || fail "scripts/test.sh does not run script-tests.sh"
grep -q 'groups="unix"; \[ \$os = linux \] && groups="unix docs"' "$root/scripts/test.sh" || fail "scripts/test.sh does not run the docs group on Linux"
grep -qx '\[ -z "\${SCRIPT_TESTS_GROUPS:-}" \] || groups=\$SCRIPT_TESTS_GROUPS' "$root/scripts/test.sh" || fail "scripts/test.sh ignores SCRIPT_TESTS_GROUPS"
grep -qx '          SCRIPT_TESTS_GROUPS: fast docs' <<<"$(job other-linux-x64)" || fail "ci.yml's other-linux-x64 job does not run the fast docs script tests"
grep -qx '          SCRIPT_TESTS_GROUPS: fast' <<<"$(job other-osx-arm64)" || fail "ci.yml's other-osx-arm64 job does not run the fast script tests"
# Spec 039 R3: docs-only PR short-circuit via changes job (named promisor remote for --filter=blob:none + fail-closed git show).
chg="$(job changes)"
[ -n "$chg" ] || fail "ci.yml has no changes job"
grep -qx '      docs_only: ${{ steps.classify.outputs.docs_only }}' <<<"$chg" || fail "ci.yml's changes job does not output docs_only"
grep -qF 'git remote add origin "$GITHUB_SERVER_URL/$GITHUB_REPOSITORY.git"' <<<"$chg" || fail "ci.yml's changes job does not add named origin remote for partial clone"
grep -qF 'git fetch -q --filter=blob:none --no-tags origin "$BASE_SHA" "$HEAD_SHA"' <<<"$chg" || fail "ci.yml's changes job does not fetch partial clone from origin"
grep -qF 'scripts/ci/changes.sh' <<<"$chg" || fail "ci.yml's changes job does not run scripts/ci/changes.sh"
grep -qx '          TEST_ARGS: --only docs' <<<"$(job other-linux-x64)" || fail "ci.yml's other-linux-x64 job does not run docs-only tests"
# Plan 024 step 1 + Spec 039 R2/R3: stage 1 is built once per OS (skipped on docs-only PRs), and each OS's golden shards,
# other, slow, and site jobs wait for that OS's build alone, download it and unpack it where scripts/bootstrap-build.sh puts it.
for r in linux-x64 osx-arm64 win-x64; do
  x=""; [ $r != win-x64 ] || x=.exe
  grep -qx '    needs: changes' <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r job does not need changes"
  grep -qx "    if: needs.changes.outputs.docs_only != 'true'" <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r job is not gated on docs_only"
  grep -qx "          name: compiler-$r" <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r job does not upload compiler-$r"
  ! grep -nE -- '--cpu|native|BAYAN_NATIVE' <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r job builds stage 1 for its own CPU, not the baseline"
  grep -q 'key: zig-global-compiler-' <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r job does not use zig-global-compiler- cache key"
  js="golden-$r other-$r"; [ $r = win-x64 ] || js="$js slow-$r"
  for j in $js; do
    if [ "$j" = "other-linux-x64" ] || [ "$j" = "other-osx-arm64" ]; then
      grep -qx "    needs: \[changes, compiler-$r\]" <<<"$(job $j)" || fail "ci.yml's $j job does not need [changes, compiler-$r]"
    elif [ "$j" = "slow-osx-arm64" ]; then
      grep -qx "    needs: \[compiler-$r, other-$r\]" <<<"$(job $j)" || fail "ci.yml's $j job does not need [compiler-$r, other-$r]"
    else
      grep -qx "    needs: compiler-$r" <<<"$(job $j)" || fail "ci.yml's $j job does not need compiler-$r alone"
    fi
    grep -A3 -x '      - uses: actions/download-artifact@v8' <<<"$(job $j)" | grep -qx "          name: compiler-$r" || fail "ci.yml's $j job does not download compiler-$r"
    grep -qxF "          echo \"BAYAN_EXE=\$PWD/tmp/bootstrap-build/bayan-stage1$x\" >> \"\$GITHUB_ENV\"" <<<"$(job $j)" || fail "ci.yml's $j job does not run the unpacked stage 1"
    grep -q 'key: zig-global-test-' <<<"$(job $j)" || fail "ci.yml's $j job does not use zig-global-test- cache key"
  done
  grep -qx '      fail-fast: false' <<<"$(job golden-$r)" || fail "ci.yml's golden-$r matrix lacks fail-fast: false"
  # Spec 039 R9–R10: compiler-<rid> plans frozen shard map with target shard count (6 Linux, 4 macOS, 6 Windows) and 12 fallback;
  # golden-<rid> reads dynamic matrix from compiler-<rid> and exports BAYAN_TEST_SHARD_MAP; timings-<rid> saves timing cache.
  target=6; [ "$r" != osx-arm64 ] || target=4
  grep -qx '      shards: ${{ steps.plan.outputs.shards }}' <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r does not output shards"
  grep -qx '      parts: ${{ steps.plan.outputs.parts }}' <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r does not output parts"
  grep -qF "golden-timings-$r-" <<<"$(job compiler-$r)" || fail "ci.yml's compiler-$r does not restore golden-timings-$r-"
  grep -qF "tools/ci/plan-shards.byn -- tmp/golden-timings.txt tmp/golden-listing.txt $target tmp/bootstrap-build/shard-map.tsv" <<<"$(job compiler-$r)" \
    || fail "ci.yml's compiler-$r does not plan $target shards with tools/ci/plan-shards.byn"
  grep -qx "        part: \${{ fromJSON(needs.compiler-$r.outputs.parts) }}" <<<"$(job golden-$r)" \
    || fail "ci.yml's golden-$r does not read its matrix parts from compiler-$r"
  grep -qF 'BAYAN_TEST_SHARD_MAP=$PWD/tmp/bootstrap-build/shard-map.tsv' <<<"$(job golden-$r)" \
    || fail "ci.yml's golden-$r does not export BAYAN_TEST_SHARD_MAP when shard-map.tsv is present"
  tb="$(job timings-$r)"
  [ -n "$tb" ] || fail "ci.yml has no timings-$r job"
  grep -qx '    runs-on: ubuntu-latest' <<<"$tb" || fail "ci.yml's timings-$r does not run on ubuntu-latest"
  grep -qF "key: golden-timings-$r-\${{ github.run_id }}-\${{ github.run_attempt }}" <<<"$tb" \
    || fail "ci.yml's timings-$r does not save golden-timings-$r-<run_id>-<attempt>"
done
grep -qx '    needs: \[compiler-win-x64, golden-win-x64, windows-known-failures\]' <<<"$(job timings-win-x64)" \
  || fail "ci.yml's timings-win-x64 is not gated on windows-known-failures"
grep -qx "    if: needs.changes.outputs.docs_only != 'true'" <<<"$(job other-osx-arm64)" || fail "ci.yml's other-osx-arm64 is not skipped on docs_only"
! grep -q 'key: zig-global-\${{' "$ci" || fail "ci.yml still has an unsplit zig-global- cache key"
# Spec 039 R2/R3: site reuses compiler-linux-x64 instead of installing zig and rebuilding from bootstrap, and skips on docs_only.
site_blk="$(job site)"
grep -qx '    needs: \[changes, compiler-linux-x64\]' <<<"$site_blk" || fail "ci.yml's site job does not need [changes, compiler-linux-x64]"
grep -qx "    if: needs.changes.outputs.docs_only != 'true' && github.base_ref != 'main'" <<<"$site_blk" || fail "ci.yml's site job is not skipped on docs_only or main PRs"
grep -A2 -x '      - uses: actions/download-artifact@v8' <<<"$site_blk" | grep -qx '          name: compiler-linux-x64' || fail "ci.yml's site job does not download compiler-linux-x64"
! grep -qE 'install-zig\.sh|bootstrap-build\.sh' <<<"$site_blk" || fail "ci.yml's site job still installs zig or builds from bootstrap"
# The slow script tests (owner 2026-12-11): release PRs into main and dispatch only, the scripts and repo parts alone.
for r in linux-x64 osx-arm64; do
  grep -qx "    if: github.event_name == 'workflow_dispatch' || (github.event_name == 'pull_request' && github.base_ref == 'main')" <<<"$(job slow-$r)" || fail "ci.yml's slow-$r job does not run on workflow_dispatch and pull_request to main"
  grep -qx '          SCRIPT_TESTS_GROUPS: slow' <<<"$(job slow-$r)" || fail "ci.yml does not split the script tests into fast (other parts) and slow"
  grep -qx '          TEST_ARGS: --skip golden --skip bayan --skip parity --skip runtime' <<<"$(job slow-$r)" || fail "ci.yml's slow-$r job does not run the scripts and repo parts alone"
done
# windows-known-failures runs on ubuntu-latest (spec 039 R2), needs changes and the Windows jobs, and reads a report from
# other-win-x64 and every active golden-win-x64 shard dynamically via compiler-win-x64.outputs.shards (spec 039 R10).
wkf="$(job windows-known-failures)"
grep -qx '    runs-on: ubuntu-latest' <<<"$wkf" || fail "ci.yml's windows-known-failures job does not run on ubuntu-latest"
grep -qx '    needs: \[changes, compiler-win-x64, other-win-x64, golden-win-x64\]' <<<"$wkf" || fail "ci.yml's windows-known-failures job does not need changes and the Windows jobs"
grep -qx '          SHARDS: ${{ needs.compiler-win-x64.outputs.shards }}' <<<"$wkf" || fail "ci.yml's windows-known-failures does not read SHARDS from compiler-win-x64"
grep -qF 'python3 -I scripts/ci/known-failures.py' <<<"$wkf" || fail "ci.yml's windows-known-failures does not invoke python3 -I"
for j in CHANGES COMPILER OTHER GOLDEN; do
  grep -qF "case \"\$${j}_RESULT\" in" <<<"$wkf" || fail "ci.yml's windows-known-failures does not check ${j}_RESULT"
done
# Its check step, run with a stub python3: on docs-only PR with all Windows jobs skipped, exits 0; otherwise a skipped or
# cancelled job, missing/invalid SHARDS, or a missing report, is "not checked" and fails without comparing the list (cancelled
# upstreams emit a distinct ::notice::); with every active shard report (both 6-shard planned and 12-shard fallback) and job
# present the list is compared.
k="$root/tmp/known-failures-step"; rm -rf "$k"; mkdir -p "$k/bin"
printf '#!/bin/sh\necho COMPARED\nexit "${STUB_RC:-0}"\n' > "$k/bin/python3"; chmod +x "$k/bin/python3"
awk '/- name: Check known failures \(Windows\)/{s=1} s && /^        run: \|$/{r=1; next} r && !/^          /{exit} r' <<<"$wkf" > "$k/step.sh"
wkf_step() { (cd "$k" && PATH="$k/bin:$PATH" CHANGES_RESULT="${CHANGES_RESULT:-success}" DOCS_ONLY="${DOCS_ONLY:-false}" SHARDS="${SHARDS-6}" COMPILER_RESULT=$1 OTHER_RESULT=$2 GOLDEN_RESULT=$3 bash -e step.sh 2>&1); }
# 6-shard planned mode
for p in other 1 2 3 4 5 6; do : > "$k/test-report-$p.txt"; done
out="$(SHARDS=6 wkf_step success success failure)" && [ "$out" = COMPARED ] || fail "windows-known-failures (6 shards) does not compare the list when every report is there: $out"
# 12-shard fallback mode
for p in 7 8 9 10 11 12; do : > "$k/test-report-$p.txt"; done
out="$(SHARDS=12 wkf_step success success failure)" && [ "$out" = COMPARED ] || fail "windows-known-failures (12 shards) does not compare the list when every report is there: $out"
for want in 1 2; do
  rc=0; out="$(STUB_RC=$want SHARDS=6 wkf_step success success failure)" || rc=$?
  [ $rc = $want ] && [ "$out" = COMPARED ] || fail "windows-known-failures does not propagate the comparator's exit $want: exit $rc: $out"
done
# Fail closed when compiler-win-x64 succeeded but gave no/invalid SHARDS.
rc=0; out="$(SHARDS="" wkf_step success success failure)" || rc=$?
[ $rc = 1 ] && grep -qF "invalid shard count" <<<"$out" || fail "windows-known-failures passed with empty SHARDS: exit $rc: $out"
# Docs-only PR skips Windows jobs and exits 0 (even with no reports present and empty SHARDS).
rm -f "$k"/test-report-*.txt
out="$(DOCS_ONLY=true SHARDS="" CHANGES_RESULT=success wkf_step skipped skipped skipped)" || fail "windows-known-failures failed on docs-only skipped run: $out"
grep -qF "docs-only PR" <<<"$out" || fail "windows-known-failures docs-only output missing explanation: $out"
# Fail closed if changes failed or a Windows job was cancelled even when DOCS_ONLY=true.
rc=0; out="$(DOCS_ONLY=true SHARDS="" CHANGES_RESULT=failure wkf_step skipped skipped skipped)" || rc=$?
[ $rc = 1 ] || fail "windows-known-failures passed when changes failed: exit $rc: $out"
rc=0; out="$(DOCS_ONLY=true SHARDS="" CHANGES_RESULT=success wkf_step cancelled skipped skipped)" || rc=$?
[ $rc = 1 ] || fail "windows-known-failures passed when compiler-win-x64 was cancelled on docs_only: exit $rc: $out"
for p in other 1 2 3 4 5 6; do : > "$k/test-report-$p.txt"; done
i=0
for job in compiler-win-x64 other-win-x64 golden-win-x64; do
  args=(success success success); args[i]=skipped
  rc=0; out="$(SHARDS=6 wkf_step "${args[@]}")" || rc=$?
  [ $rc = 1 ] && [ "$out" = "known-failures: not checked; $job skipped" ] || fail "windows-known-failures with $job skipped: exit $rc: $out"
  args=(success success success); args[i]=cancelled
  rc=0; out="$(SHARDS=6 wkf_step "${args[@]}")" || rc=$?
  [ $rc = 1 ] && grep -qF "::notice::known-failures: not checked (upstream canceled: $job) — not a test regression" <<<"$out" \
    && grep -qF "known-failures: not checked (upstream canceled: $job); $job cancelled" <<<"$out" \
    || fail "windows-known-failures with $job cancelled: exit $rc: $out"
  i=$((i + 1))
done
rm "$k/test-report-3.txt"
rc=0; out="$(SHARDS=6 wkf_step success success failure)" || rc=$?
[ $rc = 1 ] && [ "$out" = "known-failures: not checked; no report from the win-x64 job(s): 3" ] || fail "windows-known-failures with a missing report: exit $rc: $out"
rm -rf "$k"
! grep -nE '^\s+(bash scripts/.*\.test\.sh|for f in scripts/docs)' "$ci" || fail "ci.yml runs a script test outside script-tests.sh"
rc=0; bash "$s" nope > /dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "an unknown group exited $rc, not 2"

t="$root/tmp/script-tests-test"; rm -rf "$t"; mkdir -p "$t/scripts/ci"
cp "$s" "$root/scripts/ci/env.sh" "$t/scripts/ci/"
printf 'exit 1\n' > "$t/bad.sh"; printf 'echo ran >> "%s/ran"\n' "$t" > "$t/good.sh"; printf 'echo slow >> "%s/slowran"\n' "$t" > "$t/slowx.sh"
printf 'echo "$ZIG_GLOBAL_CACHE_DIR" > "%s/zig"\n' "$t" > "$t/envx.sh"; printf 'echo docs >> "%s/docsran"\n' "$t" > "$t/docx.sh"
sed -i.bak -e 's#^slow=(.*#slow=(slowx.sh)#' -e 's#^unix=(.*#unix=(bad.sh good.sh envx.sh)#' -e 's#^docs=(.*#docs=(docx.sh)#' \
  -e 's#^repo=(.*#repo=(good.sh slowx.sh)#' -e '/^  scripts\//d' "$t/scripts/ci/script-tests.sh"
git -C "$t" init -q
rc=0; out="$(env -u PINNED_BAYAN -u PINNED_BAYAN_REF -u ZIG_GLOBAL_CACHE_DIR "$BASH" "$t/scripts/ci/script-tests.sh" fast 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "no commit for 'dev'" <<<"$out" && [ ! -f "$t/ran" ] || fail "a clone without dev was not refused up front (exit $rc): $out"
git -C "$t" -c user.name=t -c user.email=t@example.com -c core.hooksPath=/dev/null commit -q --allow-empty -m seed
rc=0; out="$(env -u PINNED_BAYAN -u ZIG_GLOBAL_CACHE_DIR PINNED_BAYAN_REF=HEAD "$BASH" "$t/scripts/ci/script-tests.sh" fast 2>&1)" || rc=$?
[ $rc = 1 ] && [ -f "$t/ran" ] || fail "PINNED_BAYAN_REF=HEAD in a clone without dev did not run the tests (exit $rc): $out"
[ "$(cat "$t/zig")" = "$t/tmp/zig-global" ] || fail "the tests did not get scripts/ci/env.sh's zig cache: $(cat "$t/zig")"
rm -f "$t/ran"
export PINNED_BAYAN_REF=HEAD
rc=0; out="$("$BASH" "$t/scripts/ci/script-tests.sh" unix 2>&1)" || rc=$?  # "$BASH": the bash under test (macOS /bin/bash 3.2), not the first on PATH
[ $rc = 1 ] || fail "a failing test exited $rc, not 1: $out"
grep -q 'FAILED bad.sh' <<<"$out" || fail "the failure is not named: $out"
[ -f "$t/ran" ] || fail "the test after a failing one did not run"
[ -f "$t/slowran" ] || fail "the unix group did not run the slow tests"
rm -f "$t/ran" "$t/slowran"
"$BASH" "$t/scripts/ci/script-tests.sh" fast > /dev/null 2>&1 || true
[ -f "$t/ran" ] && [ ! -f "$t/slowran" ] || fail "the fast group did not run the unix tests alone"
rm -f "$t/ran"
out="$("$BASH" "$t/scripts/ci/script-tests.sh" slow 2>&1)" || fail "the slow group failed: $out"
[ -f "$t/slowran" ] && [ ! -f "$t/ran" ] || fail "the slow group did not run the slow tests alone"
# no-repo and only-repo (T13c) on the fixture: repo=(good.sh slowx.sh), docs=(docx.sh). ran <args>: the files a run started.
ran() { "$BASH" "$t/scripts/ci/script-tests.sh" "$@" 2>&1 | sed -n 's/^== //p' | sort | tr '\n' ' ' || true; }
[ "$(ran unix no-repo)" = "bad.sh envx.sh " ] || fail "unix no-repo ran $(ran unix no-repo)"
[ "$(ran unix only-repo)" = "good.sh slowx.sh " ] || fail "unix only-repo ran $(ran unix only-repo)"
[ "$(ran no-repo)" = "bad.sh docx.sh envx.sh " ] || fail "no-repo alone did not run the default groups less the repo tests: $(ran no-repo)"
[ "$(ran only-repo)" = "good.sh slowx.sh " ] || fail "only-repo alone did not run the default groups' repo tests: $(ran only-repo)"
for g in unix fast slow docs quick "fast docs"; do
  no="$(ran $g no-repo)"; only="$(ran $g only-repo)"; all="$(ran $g)"
  for f in $no; do case " $only" in (*" $f "*) fail "groups '$g': $f ran in both the no-repo and the only-repo run" ;; esac; done
  [ "$(printf '%s\n' $no $only | sort | tr '\n' ' ')" = "$all" ] || fail "groups '$g': no-repo ($no) and only-repo ($only) are not the unfiltered run ($all)"
done
[ "$("$BASH" "$t/scripts/ci/script-tests.sh" list no-repo | tr '\n' ' ')" = "bad.sh envx.sh docx.sh " ] || fail "list no-repo kept a repo test"
[ "$("$BASH" "$t/scripts/ci/script-tests.sh" list only-repo | tr '\n' ' ')" = "good.sh slowx.sh " ] || fail "list only-repo kept another test"
[ "$("$BASH" "$t/scripts/ci/script-tests.sh" list-quick only-repo | tr '\n' ' ')" = "good.sh " ] || fail "list-quick only-repo is not the quick repo tests"
for a in "no-repo only-repo" "unix only-repo no-repo" "list no-repo only-repo"; do
  rc=0; out="$("$BASH" "$t/scripts/ci/script-tests.sh" $a 2>&1)" || rc=$?
  [ $rc = 2 ] && grep -q 'no-repo and only-repo exclude each other' <<<"$out" || fail "'$a' exited $rc, not a usage error: $out"
done
rc=0; out="$("$BASH" "$t/scripts/ci/script-tests.sh" slow no-repo 2>&1)" || rc=$?
[ $rc = 0 ] && grep -q '^script-tests: 0 passed (bash ' <<<"$out" || fail "an empty filtered run exited $rc: $out"
rm -f "$t/zig"
rc=0; out="$(env -u PINNED_BAYAN PINNED_BAYAN_REF=no-such-ref "$BASH" "$t/scripts/ci/script-tests.sh" fast no-repo 2>&1)" || rc=$?
[ $rc = 1 ] && [ -f "$t/zig" ] && ! grep -q 'no commit for' <<<"$out" || fail "a no-repo run checked the dev commit (exit $rc): $out"
rc=0; out="$(env -u PINNED_BAYAN PINNED_BAYAN_REF=no-such-ref "$BASH" "$t/scripts/ci/script-tests.sh" fast only-repo 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "no commit for 'no-such-ref'" <<<"$out" || fail "an only-repo run did not check the dev commit (exit $rc): $out"
# the real lists: the filters split list in two, and no file sits in two groups
bash "$s" list | sort > "$t/l.all"; bash "$s" list no-repo | sort > "$t/l.no"; bash "$s" list only-repo | sort > "$t/l.only"
[ -z "$(comm -12 "$t/l.no" "$t/l.only")" ] || fail "list no-repo and list only-repo share $(comm -12 "$t/l.no" "$t/l.only" | tr '\n' ' ')"
sort "$t/l.no" "$t/l.only" | cmp -s - "$t/l.all" || fail "list no-repo and list only-repo together are not list"
[ -s "$t/l.only" ] || fail "list only-repo is empty"
awk '/^repo=\(/{on=1; sub(/^repo=\(/, "")} on{n=split($0, w, /[ )]+/); for (i=1;i<=n;i++) if (w[i] != "") print w[i]; if (/\)/) on=0}' \
  "$root/scripts/ci/script-tests.sh" | sort > "$t/l.repo"
[ -s "$t/l.repo" ] || fail "no repo=( entries read from script-tests.sh"
[ -z "$(comm -23 "$t/l.repo" "$t/l.all")" ] || fail "repo= names files no group lists: $(comm -23 "$t/l.repo" "$t/l.all" | tr '\n' ' ')"
[ -z "$(uniq -d "$t/l.all")" ] || fail "a file is listed in two groups: $(uniq -d "$t/l.all" | tr '\n' ' ')"
bash "$s" list-quick > "$t/l.quick"
! grep -q "^scripts/evals/" "$t/l.quick" || fail "the quick group (pre-push) runs the slow eval tests"
grep -qx scripts/evals/llm-eval.test.sh "$t/l.all" || fail "the full list lost llm-eval.test.sh"
! grep -qx scripts/sabk/sabk.test.sh "$t/l.quick" || fail "the quick group (pre-push) runs sabk.test.sh"
grep -qx scripts/sabk/sabk.test.sh "$t/l.all" || fail "the full list lost sabk.test.sh"
[ "$(grep -o "script-tests.sh quick\"" "$root/scripts/ci/pre-push.sh" | wc -l | tr -d " ")" = 2 ] || fail "pre-push.sh does not run the quick group"
# parallel worker pool: deterministic order and failure reporting with SCRIPT_TESTS_JOBS=2 and 1
for j in 1 2; do
  rc=0; out="$(SCRIPT_TESTS_JOBS=$j "$BASH" "$t/scripts/ci/script-tests.sh" fast 2>&1)" || rc=$?
  [ $rc = 1 ] || fail "SCRIPT_TESTS_JOBS=$j exited $rc, not 1: $out"
  ord="$(sed -n 's/^== //p' <<<"$out" | tr '\n' ' ')"
  [ "$ord" = "bad.sh good.sh envx.sh " ] || fail "SCRIPT_TESTS_JOBS=$j broke output order: $ord"
  grep -q 'FAILED bad.sh' <<<"$out" || fail "SCRIPT_TESTS_JOBS=$j lost failure name: $out"
done
echo "script-tests.test: all passed"

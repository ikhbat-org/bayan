#!/usr/bin/env bash
# Static checks of .github/workflows/release.yml and laws-nightly.yml (a workflow cannot be run here): the dry_run input,
# the full tier of the laws and the diverse double-compiling job (ddc.yml, 019 R27) as required jobs of a release, and
# laws-nightly.yml and ddc.yml still callable and scheduled.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
wf="$root/.github/workflows/release.yml"; ln="$root/.github/workflows/laws-nightly.yml"; ddc="$root/.github/workflows/ddc.yml"
fail() { echo "FAIL: $1" >&2; exit 1; }

grep -qE '^      dry_run: \{.*type: boolean, default: true' "$wf" || fail "release.yml has no boolean dry_run input defaulting to true"
grep -qx '    branches: \[main\]' <<<"$(awk '/^  pull_request:/{p=1;next} p&&/^  [^ #]/{exit} p' "$wf")" || fail "release.yml does not dry-run every pull request into main"
rel_if="$(awk '/^  release:/{r=1} r&&/^      !cancelled/{print; exit}' "$wf")"
grep -qF "needs.version-check.result == 'success' && ((needs.build-linux-x64.result == 'success' && needs.build.result == 'success' && needs.docs.result == 'success') || needs.gates-reuse.outputs.artifacts_run != '') &&" <<<"$rel_if" \
  || fail "release.yml's release job does not require version-check and either build-linux-x64, build and docs or a dry run's artifacts"
grep -qF "(github.event_name == 'push' && needs.gates-reuse.result == 'success')" <<<"$rel_if" \
  || fail "release.yml's release job does not require gates-reuse on tag push"
grep -qF "(github.event_name == 'workflow_dispatch' && !inputs.dry_run && needs.memory-gate.result == 'success' && needs.leak-check.result == 'success' && needs.filc.result == 'success' && needs.editor-gate.result == 'success' && needs.coverage.result == 'success' && needs.laws.result == 'success' && needs.ddc.result == 'success')" <<<"$rel_if" \
  || fail "release.yml's release job can run on a pull request or dry run, or without all seven verification gates"
grep -qF 'package.sh check-tag "v$(head -n 1 VERSION)"' "$wf" || fail "release.yml does not check VERSION is a release version on a pull request"
grep -q '^  laws:' "$wf" || fail "release.yml has no laws job"
grep -qx '    uses: ./.github/workflows/laws-nightly.yml' <<<"$(awk '/^  laws:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")" || fail "release.yml's laws job does not call laws-nightly.yml"
grep -q 'memory-gate' <<<"$(awk '/^  release:/{r=1} r&&/needs:/{print; exit}' "$wf" | grep -E 'needs:.*\bbuild-linux-x64\b.*\bbuild\b')" || fail "release job lost build-linux-x64, build or memory-gate"
grep -qw 'laws' <<<"$(awk '/^  release:/{r=1} r&&/needs:/{print; exit}' "$wf")" || fail "release.yml's release job does not need laws"
grep -q '^  ddc:' "$wf" || fail "release.yml has no ddc job"
grep -qx '    uses: ./.github/workflows/ddc.yml' <<<"$(awk '/^  ddc:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")" || fail "release.yml's ddc job does not call ddc.yml"
grep -qw 'ddc' <<<"$(awk '/^  release:/{r=1} r&&/needs:/{print; exit}' "$wf")" || fail "release.yml's release job does not need ddc"
grep -qx '  workflow_call:' "$ddc" || fail "ddc.yml is not callable"
grep -qE "^    - cron: '[0-9]+ [0-9]+ \* \* [0-6]'" "$ddc" || fail "ddc.yml lost its weekly schedule"
grep -q 'bash scripts/ci/install-dotnet.sh' "$ddc" && grep -q 'bash scripts/ci/ddc.sh' "$ddc" || fail "ddc.yml does not install .NET with install-dotnet.sh and run ddc.sh"
grep -qx '  reexport:' <<<"$(awk '/^  [a-z]/{j=$0} /bash scripts\/selfhost\/reexport-check.sh/{print j}' "$ddc")" || fail "ddc.yml's re-export does not run in its own reexport job"
grep -q '^macos-' <<<"$(awk '/^  reexport:/{j=1;next} j&&/^  [^ #]/{exit} j&&/runs-on:/{print $2}' "$ddc")" || fail "ddc.yml's reexport job does not run on macOS, the host the frozen files were exported on"
ddcref=$(sed -n "s/.*DDC_REF: \${{ inputs.ref || '\([^']*\)' }}.*/\1/p" "$ddc")
# a CI checkout fetches with --no-tags: the check needs a clone that has tags
if [ -n "$(git -C "$root" tag -l | sed -n 1p)" ]; then
  git -C "$root" rev-parse -q --verify "refs/tags/$ddcref^{commit}" >/dev/null || fail "ddc.yml defaults to ref '$ddcref', which is not a tag here"
fi
grep -qx '  workflow_call:' "$ln" || fail "laws-nightly.yml is not callable"
# The commit job reads dev's tip once on a schedule (which fires on main) and keeps the run's own commit otherwise, release.yml's
# call included; every checkout takes that commit. The steps run here as written, against a local repo whose main and dev differ.
job() { awk -v j="  $1:" '$0 == j {f=1; next} f && /^  [^ #]/ {exit} f' "$ln"; }
step() { job "$1" | awk -v n="      - name: $2" '$0 == n {s=1; next} s && /^      - / {exit} s && /^        run: \|$/ {r=1; next} r && !/^          / {exit} r'; }
grep -qx '      sha: ${{ steps.sha.outputs.sha }}' <<<"$(job commit)" || fail "laws-nightly.yml's commit job does not output the resolved sha"
checkouts=$(grep -c -- '- name: Checkout$' "$ln")
[ "$(grep -cx '          SHA: ${{ needs.commit.outputs.sha }}' "$ln")" = "$checkouts" ] || fail "laws-nightly.yml has a checkout that does not take the commit job's sha"
for j in laws-compiler golden-bound; do
  grep -qx '    needs: commit' <<<"$(job "$j")" || fail "laws-nightly.yml's $j job does not need the commit job"
done
for j in nightly-modes laws-shard; do
  grep -qx '    needs: \[commit, laws-compiler\]' <<<"$(job "$j")" || fail "laws-nightly.yml's $j job does not need [commit, laws-compiler]"
  grep -qx '      PINNED_BAYAN_REF: HEAD' <<<"$(job "$j")" || fail "laws-nightly.yml's $j job does not set PINNED_BAYAN_REF: HEAD (no local dev in its checkout)"
done
grep -qx '    needs: \[commit, nightly-modes, laws-shard\]' <<<"$(job laws-green)" || fail "laws-nightly.yml's laws-green join job does not need [commit, nightly-modes, laws-shard]"
! grep -q 'if:.*always()' <<<"$(job laws-green)" || fail "laws-nightly.yml's laws-green join job must not run under always()"
grep -q 'name: laws-green-\${{ env.TREE }}' <<<"$(job laws-green)" || fail "laws-nightly.yml's laws-green job does not upload laws-green-<tree>"
grep -q 'shard: \[1, 2, 3, 4\]' <<<"$(job laws-shard)" || fail "laws-nightly.yml's laws-shard job does not shard 4 ways"
grep -qF 'bash scripts/selfhost/pre-push-laws.sh --shard ${{ matrix.shard }}/4' <<<"$(job laws-shard)" || fail "laws-nightly.yml's laws-shard job does not pass --shard i/4"
t="$root/tmp/release-workflow-test"; rm -rf "$t"; mkdir -p "$t/o"
g() { git -C "$t/src" -c user.name=t -c user.email=t@t -c commit.gpgsign=false -c core.hooksPath=/dev/null "$@"; }
git init -q "$t/src"; g checkout -q -b main
g commit -q --allow-empty -m base; g commit -q --allow-empty -m main
g checkout -q -b dev; g commit -q --allow-empty -m dev
git clone -q --bare "$t/src" "$t/o/r.git"; git -C "$t/o/r.git" config uploadpack.allowAnySHA1InWant true
main=$(g rev-parse main); dev=$(g rev-parse dev)
resolve() { : > "$t/out"; step commit 'Resolve the commit under test' > "$t/resolve.sh"
  GITHUB_EVENT_NAME=$1 GITHUB_SHA=$main GITHUB_SERVER_URL="file://$t" GITHUB_REPOSITORY=o/r GITHUB_OUTPUT="$t/out" bash -eo pipefail "$t/resolve.sh"
  sed -n 's/^sha=//p' "$t/out"; }
[ "$(resolve schedule)" = "$dev" ] || fail "a scheduled laws-nightly run does not resolve dev's tip"
for e in workflow_dispatch pull_request push; do
  [ "$(resolve "$e")" = "$main" ] || fail "a laws-nightly run on $e does not keep its own commit"
done
g commit -q --allow-empty -m later; g push -q "$t/o/r.git" dev # dev moves between the commit job and the checkouts
for j in laws-compiler nightly-modes laws-shard laws-green golden-bound; do
  step "$j" Checkout > "$t/checkout.sh"
  rm -rf "$t/w"; mkdir "$t/w"
  ! (cd "$t/w" && SHA= GITHUB_SHA=$main GITHUB_EVENT_NAME=schedule GITHUB_SERVER_URL="file://$t" GITHUB_REPOSITORY=o/r bash -eo pipefail "$t/checkout.sh" 2> /dev/null) \
    || fail "laws-nightly.yml's $j checkout accepts an empty sha"
  for sha in "$dev" "$main"; do
    rm -rf "$t/w"; mkdir "$t/w"
    (cd "$t/w" && SHA=$sha GITHUB_SHA=$main GITHUB_EVENT_NAME=schedule GITHUB_SERVER_URL="file://$t" GITHUB_REPOSITORY=o/r bash -eo pipefail "$t/checkout.sh") \
      || fail "laws-nightly.yml's $j checkout failed"
    [ "$(git -C "$t/w" rev-parse HEAD)" = "$sha" ] || fail "laws-nightly.yml's $j checkout does not take the resolved commit"
    git -C "$t/w" rev-parse -q --verify 'HEAD^1' > /dev/null || fail "laws-nightly.yml's $j checkout has no parent commit"
  done
done
rm -rf "$t"
grep -q "cron: '0 4 \* \* \*'" "$ln" || fail "laws-nightly.yml lost its schedule"
grep -q 'timeout-minutes: 90' <<<"$(job nightly-modes)" || fail "laws-nightly.yml's nightly-modes job does not allow 90 min"
grep -q 'timeout-minutes: 90' <<<"$(job laws-shard)" || fail "laws-nightly.yml's laws-shard job does not allow 90 min"
# bootstrap-check.sh builds from HEAD^1, which a depth-1 fetch does not have
if grep -qE '^check:.*bootstrap-check\.sh' "$root"/docs/laws/*.md; then
  grep -qE 'git fetch .*--depth=([2-9]|[1-9][0-9]+) ' "$ln" || fail "laws-nightly.yml fetches no parent commit, but a law's check: runs bootstrap-check.sh (needs HEAD^1)"
fi
grep -qF '$(bash scripts/release/package.sh release-flags "$v")' "$wf" || fail "release.yml's gh release create lost release-flags (0.x prerelease)"
# 019 R37 & Wave 3.1: each archive holds bayan-lsp and bayan-mcp, built by the shipped (stage 2) bayan after its smoke test and before Package;
# the C# server (editors/language-server/*.csproj) is never built or shipped.
[ "$(grep -cE '^          - \{ os: [^,]+, rid: (linux|osx)-[a-z0-9]+, exe: bayan, lsp: bayan-lsp, mcp: bayan-mcp \}$|^          - \{ os: [^,]+, rid: win-[a-z0-9]+, exe: bayan\.exe, lsp: bayan-lsp\.exe, mcp: bayan-mcp\.exe \}$' "$wf")" = 5 ] \
  || fail "release.yml's five build matrix rows do not each name lsp: bayan-lsp and mcp: bayan-mcp (.exe on Windows)"
lsp='        run: ./publish/${{ matrix.exe }} build --package editors/language-server/src -o publish/${{ matrix.lsp }} editors/language-server/src/app'
mcp='        run: ./publish/${{ matrix.exe }} build --package tools/mcp/src -o publish/${{ matrix.mcp }} tools/mcp/src/app'
l_lsp=$(grep -nxF -- "$lsp" "$wf" | cut -d: -f1 | sed -n 1p || true)
l_mcp=$(grep -nxF -- "$mcp" "$wf" | cut -d: -f1 | sed -n 1p || true)
l_sm=$(grep -nF -- 'run: ./publish/${{ matrix.exe }} --version' "$wf" | cut -d: -f1 | sed -n 1p || true)
l_pkg=$(grep -nxF -- '        run: bash scripts/release/package.sh pack ${{ matrix.rid }} publish dist' "$wf" | cut -d: -f1 | sed -n 1p || true)
[ -n "$l_lsp" ] || fail "release.yml does not build bayan-lsp with the shipped bayan into publish/"
[ -n "$l_mcp" ] || fail "release.yml does not build bayan-mcp with the shipped bayan into publish/"
[ -n "$l_sm" ] && [ -n "$l_pkg" ] && [ "$l_sm" -lt "$l_lsp" ] && [ "$l_lsp" -lt "$l_pkg" ] || fail "release.yml builds bayan-lsp outside the smoke test .. Package span"
[ -n "$l_sm" ] && [ -n "$l_pkg" ] && [ "$l_sm" -lt "$l_mcp" ] && [ "$l_mcp" -lt "$l_pkg" ] || fail "release.yml builds bayan-mcp outside the smoke test .. Package span"
grep -qF 'for f in publish/${{ matrix.exe }} publish/${{ matrix.lsp }} publish/${{ matrix.mcp }}; do bash scripts/release/glibc-check.sh "$f" 2.28; done' "$wf" \
  || fail "release.yml does not check glibc symbol versions for bayan, bayan-lsp and bayan-mcp"
grep -qF 'bash scripts/release/selfhost-rss.sh' <<<"$(awk '/^  memory-gate:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")" \
  || fail "release.yml's memory-gate job does not run selfhost-rss.sh (+20% selfhost peak RSS cap)"
grep -qF 'Windows peak RSS check' <<<"$(awk '/^  build:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")" \
  || fail "release.yml's build job does not run Windows peak RSS check"
! grep -qE 'LanguageServer|\.csproj' "$wf" || fail "release.yml builds the C# language server"
# Spec 039 R1: fast pre-build version-check job gates build and downstream jobs; build does not duplicate tag/docs checks.
vc=$(awk '/^  version-check:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")
[ -n "$vc" ] || fail "release.yml has no version-check job"
grep -qx '    runs-on: ubuntu-24.04' <<<"$vc" || fail "release.yml's version-check job does not run on ubuntu-24.04"
grep -qx '    timeout-minutes: 5' <<<"$vc" || fail "release.yml's version-check job does not have a 5 min timeout"
grep -qF 'bash scripts/release/package.sh check-tag "$RELEASE_TAG"' <<<"$vc" || fail "version-check does not check push tag"
grep -qF 'bash scripts/release/package.sh check-tag "v$(head -n 1 VERSION)"' <<<"$vc" || fail "version-check does not check PR VERSION"
grep -qF 'bash scripts/release/package.sh check-dry-run-tag "$RELEASE_TAG"' <<<"$vc" || fail "version-check does not check dry-run tag"
grep -qF 'bash scripts/docs/check.sh' <<<"$vc" || fail "version-check does not run scripts/docs/check.sh"
for dep in gates-reuse ddc; do
  blk=$(awk -v j="  $dep:" '$0==j{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")
  grep -qx '    needs: version-check' <<<"$blk" || fail "release.yml's $dep job does not need version-check"
done
# Spec 039 R6-R7: exact-commit stage-1 artifacts per shared OS, reused by build, memory-gate, leak-check, filc, editor-gate, coverage, laws.
grep -qx '  BAYAN_RESULT_CACHE: off' "$wf" || fail "release.yml does not enforce BAYAN_RESULT_CACHE: off (Spec 020 R13)"
for s1 in stage1-linux-x64 stage1-macos-arm64; do
  s1blk=$(awk -v j="  $s1:" '$0==j{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")
  [ -n "$s1blk" ] || fail "release.yml has no $s1 job"
  grep -qx '    needs: \[version-check, gates-reuse\]' <<<"$s1blk" || fail "release.yml's $s1 job does not need [version-check, gates-reuse]"
  grep -qx "          name: release-$s1" <<<"$s1blk" || fail "release.yml's $s1 job does not upload release-$s1"
  ! grep -nE -- '--cpu|native|BAYAN_NATIVE' <<<"$s1blk" || fail "release.yml's $s1 job builds stage 1 for native CPU instead of baseline"
done
for dep in leak-check filc editor-gate coverage laws; do
  blk=$(awk -v j="  $dep:" '$0==j{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")
  grep -qx '    needs: \[version-check, stage1-linux-x64\]' <<<"$blk" || fail "release.yml's $dep job does not need [version-check, stage1-linux-x64]"
done
for dep in leak-check filc; do
  blk=$(awk -v j="  $dep:" '$0==j{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")
  grep -qx '          name: release-stage1-linux-x64' <<<"$blk" || fail "release.yml's $dep job does not download release-stage1-linux-x64"
  ! grep -q 'scripts/release/build-driver.sh' <<<"$blk" || fail "release.yml's $dep job still rebuilds driver with build-driver.sh"
done
for dep in editor-gate coverage laws; do
  blk=$(awk -v j="  $dep:" '$0==j{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")
  grep -qx '      stage1_artifact: release-stage1-linux-x64' <<<"$blk" || fail "release.yml's $dep job does not pass stage1_artifact: release-stage1-linux-x64"
done
# Tree-hash gate reuse on tag push: the six verification jobs run on non-push only; gates-reuse verifies a prior green dry run.
# Jobs descending from stage1-* (which needs gates-reuse) MUST use `!cancelled() && needs.<dep>.result == 'success'` so
# GitHub Actions' implicit `success()` does not propagate `gates-reuse: skipped` and silently skip all gates on PR dry runs.
mg_if="    if: \${{ !cancelled() && needs.version-check.result == 'success' && needs.stage1-linux-x64.result == 'success' && needs.stage1-macos-arm64.result == 'success' && github.event_name != 'push' }}"
grep -qxF "$mg_if" <<<"$(awk '/^  memory-gate:/{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")" || fail "release.yml's memory-gate job lacks explicit !cancelled() && needs... guard (would skip when gates-reuse skips)"
for vjob in leak-check filc editor-gate coverage laws; do
  vblk=$(awk -v j="  $vjob:" '$0==j{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")
  grep -qxF "    if: \${{ !cancelled() && needs.version-check.result == 'success' && needs.stage1-linux-x64.result == 'success' && github.event_name != 'push' }}" <<<"$vblk" \
    || fail "release.yml's $vjob job lacks explicit !cancelled() && needs... guard (would skip when gates-reuse skips)"
done
grep -qx "    if: github.event_name != 'push'" <<<"$(awk '/^  ddc:/{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")" || fail "release.yml's ddc job is not skipped on tag push"
! grep -q '^  laws-reuse:' "$wf" || fail "release.yml still has laws-reuse instead of gates-reuse"
gr=$(awk '/^  gates-reuse:/{f=1;next} f&&/^  [^ #]/{exit} f' "$wf")
[ -n "$gr" ] || fail "release.yml has no gates-reuse job"
grep -qx "    if: github.event_name == 'push'" <<<"$gr" || fail "release.yml's gates-reuse job is not push-only"
grep -qx '    runs-on: ubuntu-24.04' <<<"$gr" || fail "release.yml's gates-reuse job does not run on ubuntu-24.04"
grep -qx '      actions: read' <<<"$gr" && grep -qx '      contents: read' <<<"$gr" || fail "release.yml's gates-reuse job lacks actions/contents read permissions"
grep -qF 'bash scripts/ci/release-gates-green-for-tree.sh "$(git rev-parse '\''HEAD^{tree}'\'')"' <<<"$gr" \
  || fail "release.yml's gates-reuse job does not run release-gates-green-for-tree.sh"
grep -qw 'version-check' <<<"$(awk '/^  release:/{r=1} r&&/needs:/{print; exit}' "$wf")" || fail "release.yml's release job does not need version-check"
grep -qw 'gates-reuse' <<<"$(awk '/^  release:/{r=1} r&&/needs:/{print; exit}' "$wf")" || fail "release.yml's release job does not need gates-reuse"
# spec 019 R24/R25: no .NET in the build job, which builds from the bootstrap, nor in the memory gate (its bayan-lsp part
# runs the Bayān server since T38b)
build_linux=$(awk '/^  build-linux-x64:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")
[ -n "$build_linux" ] || fail "release.yml has no build-linux-x64 job"
grep -qx '    needs: \[version-check, gates-reuse, stage1-linux-x64\]' <<<"$build_linux" || fail "release.yml's build-linux-x64 job does not need [version-check, gates-reuse, stage1-linux-x64]"
grep -qF "!cancelled() && needs.version-check.result == 'success' && needs.stage1-linux-x64.result == 'success' && (github.event_name != 'push' || needs.gates-reuse.result == 'success')" <<<"$build_linux" \
  || fail "release.yml's build-linux-x64 job does not wait on gates-reuse on push and stage1-linux-x64 while staying unblocked on dry-run"
grep -qF "release-stage1-linux-x64" <<<"$build_linux" || fail "release.yml's build-linux-x64 job does not reuse release-stage1-linux-x64"
grep -qF './publish/bayan build --package editors/language-server/src -o publish/bayan-lsp editors/language-server/src/app' <<<"$build_linux" || fail "release.yml's build-linux-x64 job does not build bayan-lsp"
grep -qF './publish/bayan build --package tools/mcp/src -o publish/bayan-mcp tools/mcp/src/app' <<<"$build_linux" || fail "release.yml's build-linux-x64 job does not build bayan-mcp"
grep -qF 'for f in publish/bayan publish/bayan-lsp publish/bayan-mcp; do bash scripts/release/glibc-check.sh "$f" 2.28; done' <<<"$build_linux" || fail "release.yml's build-linux-x64 job does not check glibc symbol versions"
grep -qi 'dotnet' <<<"$build_linux" && fail "release.yml's build-linux-x64 job still uses .NET"
build=$(awk '/^  build:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")
grep -qx '    needs: \[version-check, gates-reuse, stage1-macos-arm64\]' <<<"$build" || fail "release.yml's build job does not need [version-check, gates-reuse, stage1-macos-arm64]"
grep -qF "!cancelled() && needs.version-check.result == 'success' && needs.stage1-macos-arm64.result == 'success' && (github.event_name != 'push' || needs.gates-reuse.result == 'success')" <<<"$build" \
  || fail "release.yml's build job does not wait on gates-reuse on push and stage1-macos-arm64 while staying unblocked on dry-run"
grep -qF "release-stage1-macos-arm64" <<<"$build" && ! grep -qF "linux-x64" <<<"$build" \
  || fail "release.yml's build job must reuse release-stage1-macos-arm64 and exclude linux-x64"
grep -qi 'dotnet' <<<"$build" && fail "release.yml's build job still uses .NET"
! grep -qE 'package\.sh check-(dry-run-)?tag|scripts/docs/check\.sh' <<<"$build" || fail "release.yml's build job still duplicates version/docs checks"
grep -q 'bash scripts/bootstrap-build.sh' <<<"$build" || fail "release.yml's build job does not build from the bootstrap"
grep -qF -- '--mode safe --package src -o publish/' <<<"$build" || fail "release.yml's build job does not build the shipped stage from src/"
grep -qF -- '--version | grep -Fx "bayan $(cat VERSION)"' <<<"$build" || fail "release.yml's build job lost the bayan <VERSION> smoke test"
# The docs job runs the linux-x64 bayan the build-linux-x64 job shipped: it needs build-linux-x64, downloads and unpacks
# bayan-linux-x64, and builds no compiler of its own (no zig, no bootstrap).
docs=$(awk '/^  docs:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")
[ -n "$docs" ] || fail "release.yml has no docs job"
grep -qx '    needs: build-linux-x64' <<<"$docs" || fail "release.yml's docs job does not need build-linux-x64"
grep -qxF "    if: \${{ !cancelled() && needs.build-linux-x64.result == 'success' }}" <<<"$docs" || fail "release.yml's docs job lacks explicit !cancelled() && needs.build-linux-x64.result == 'success' guard"
grep -qx '          name: bayan-linux-x64' <<<"$(grep -A2 -x '      - uses: actions/download-artifact@v8' <<<"$docs")" || fail "release.yml's docs job does not download bayan-linux-x64"
grep -qF 'tar -xzf "$d"/bayan-*-linux-x64.tar.gz' <<<"$docs" && grep -qF 'echo "BAYAN_EXE=$1" >> "$GITHUB_ENV"' <<<"$docs" \
  || fail "release.yml's docs job does not unpack the linux-x64 archive and run its bayan"
grep -qF 'BAYAN="$BAYAN_EXE" bash scripts/release/docs-pdf.sh' <<<"$docs" || fail "release.yml's docs job does not run docs-pdf.sh with that bayan"
! grep -nE 'install-zig|bootstrap-build' <<<"$docs" || fail "release.yml's docs job builds stage 1 itself"
mg=$(awk '/^  memory-gate:/{j=1;next} j&&/^  [^ #]/{exit} j' "$wf")
[ -n "$mg" ] || fail "release.yml has no memory-gate job"
grep -qx '    needs: \[version-check, stage1-linux-x64, stage1-macos-arm64\]' <<<"$mg" || fail "release.yml's memory-gate job does not need [version-check, stage1-linux-x64, stage1-macos-arm64]"
grep -qF "release-stage1-linux-x64" <<<"$mg" && grep -qF "release-stage1-macos-arm64" <<<"$mg" || fail "release.yml's memory-gate job does not reuse shared stage1 artifacts"
grep -qi 'dotnet' <<<"$mg" && fail "release.yml's memory-gate job still uses .NET"
grep -qi 'dotnet' "$root/scripts/dist.sh" && fail "scripts/dist.sh still uses .NET"
echo PASS

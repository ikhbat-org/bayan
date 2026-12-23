#!/usr/bin/env bash
# Tests scripts/release/ship.sh with scratch git repos and a stub gh on PATH.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
t="$root/tmp/release-ship-test"
rm -rf "$t" && mkdir -p "$t/bin" "$t/remote.git"
trap 'rm -rf "$t"' EXIT

export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
fail() { echo "FAIL: $1" >&2; exit 1; }

# Stub gh CLI driven by env/state files in $t/gh-state
mkdir -p "$t/gh-state"
cat > "$t/bin/gh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
state="${GH_STUB_STATE:?}"
echo "$*" >> "$state/calls.log"
sub="${1:-}"; shift || true
jq_expr=""
args=("$@")
i=0
while [ $i -lt ${#args[@]} ]; do
  if [ "${args[$i]}" = "--jq" ] && [ $((i + 1)) -lt ${#args[@]} ]; then
    jq_expr="${args[$((i + 1))]}"
  fi
  i=$((i + 1))
done
emit_json() {
  local raw="$1"
  if [ -n "$jq_expr" ]; then
    printf '%s' "$raw" | jq -r "$jq_expr"
  else
    printf '%s\n' "$raw"
  fi
}
case "$sub" in
  pr)
    act="${1:-}"; shift || true
    case "$act" in
      list)
        hd=""
        for ((j = 0; j < ${#args[@]}; j++)); do
          [ "${args[$j]}" = "--head" ] && hd="${args[$((j + 1))]//\//_}"
        done
        f="$state/pr-list.json"
        [ -z "$hd" ] || [ ! -f "$state/pr-list.$hd.json" ] || f="$state/pr-list.$hd.json"
        emit_json "$(cat "$f" 2>/dev/null || echo "[]")"
        ;;
      create)
        echo "https://github.com/example/bayan/pull/42"
        ;;
      view)
        emit_json "$(cat "$state/pr-view.json" 2>/dev/null || echo '{"statusCheckRollup":[]}')"
        ;;
      merge)
        # Simulate GitHub merge of release branch into origin/main via a temp clone
        if [ -n "${GH_MERGE_REPO:-}" ] && [ -n "${GH_MERGE_VER:-}" ]; then
          mw="$state/merge-wt"
          rm -rf "$mw"
          git clone -q "$GH_MERGE_REPO" "$mw"
          git -C "$mw" -c user.name=t -c user.email=t@t -c commit.gpgsign=false checkout -q main
          git -C "$mw" -c user.name=t -c user.email=t@t -c commit.gpgsign=false merge -q --no-ff "origin/release/${GH_MERGE_VER}" -m "Merge pull request #42"
          git -C "$mw" push -q origin main
          rm -rf "$mw"
        fi
        ;;
      *) exit 1 ;;
    esac
    ;;
  workflow)
    # gh workflow run ... (recorded in calls.log)
    exit 0
    ;;
  run)
    act="${1:-}"; shift || true
    case "$act" in
      list)
        wf=""
        for ((j = 0; j < $#; j++)); do
          [ "${args[$((j + 1))]}" = "--workflow" ] && wf="${args[$((j + 2))]}"
        done
        if [ -n "$wf" ] && [ -f "$state/runs-wf.$wf.json" ]; then
          emit_json "$(cat "$state/runs-wf.$wf.json")"
          exit 0
        fi
        for a in "$@"; do
          if [ "$a" = "--branch" ]; then
            emit_json "$(cat "$state/runs-branch.json" 2>/dev/null || echo '[{"url":"https://github.com/example/bayan/actions/runs/7"}]')"
            exit 0
          fi
        done
        for a in "$@"; do
          if [ "$a" = "pages.yml" ]; then
            echo "pages-run-1"
            exit 0
          fi
        done
        cat "$state/runs.json" 2>/dev/null || echo "[]"
        ;;
      *) exit 1 ;;
    esac
    ;;
  *) exit 1 ;;
esac
EOF
chmod +x "$t/bin/gh"
export PATH="$t/bin:$PATH"
export GH_STUB_STATE="$t/gh-state" HOSTS_ARGS_FILE="$t/hosts.args"
unset PRE_PUSH_HOST

# Set up bare origin and working clone
git init -q --bare -b main "$t/remote.git"
git -C "$t/remote.git" config user.name t
git -C "$t/remote.git" config user.email t@t
r="$t/repo"
git clone -q "$t/remote.git" "$r"
g() { git -C "$r" -c user.name=t -c user.email=t@t -c commit.gpgsign=false -c tag.gpgsign=false -c core.hooksPath=/dev/null "$@"; }

mkdir -p "$r/scripts/release" "$r/scripts/docs" "$r/scripts/ci"
cp "$root/scripts/release/ship.sh" "$r/scripts/release/"
printf '0.5.6-dev\n' > "$r/VERSION"
printf '# Changelog\n\n## [Unreleased]\n\n- fix bug\n' > "$r/CHANGELOG.md"

# Stub scripts invoked by ship.sh
cat > "$r/scripts/release/cut.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
if [ "${1:-}" = "--check" ]; then
  [ -z "${STUB_CUT_FAIL:-}" ] || { echo "cut: prereq failed" >&2; exit 1; }
  exit 0
fi
[ -z "${STUB_CUT_FAIL:-}" ] || { echo "cut: prereq failed" >&2; exit 1; }
printf '%s\n' "$1" > VERSION
EOF
cat > "$r/scripts/release/next-dev.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
printf '%s-dev\n' "$1" > VERSION
if [ -n "${STUB_EXPECTED:-}" ]; then
  mkdir -p tests/cases/x
  printf '%s\n' "$1" > tests/cases/x/expected.stdout
fi
EOF
cat > "$r/scripts/dev.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
if [ -n "${STUB_REGEN_BOOT:-}" ]; then
  mkdir -p bootstrap
  printf '%s\n' "$STUB_REGEN_BOOT" > bootstrap/bayan.c
fi
EOF
mkdir -p "$r/scripts/hosts"
cat > "$r/scripts/hosts/run.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
echo "$*" >> "${HOSTS_ARGS_FILE:?}"
mkdir -p bootstrap
echo "remote-regen" > bootstrap/bayan.c
git add -A -- bootstrap/
git commit -q -m "chore(bootstrap): regenerate (host stub)"
EOF
cp "$root/scripts/ci/golden-commit-check.sh" "$r/scripts/ci/"
mkdir -p "$r/tests/cases"
printf 'tag\tv0.0.0\n' > "$r/tests/cases/FREEZE.tsv"
# stub freeze-check: --write lists every expected.stdout; <rev> refuses a rev whose expected.stdout the manifest lacks
cat > "$r/scripts/ci/freeze-check.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
if [ "$1" = "--write" ]; then
  grep -v '^file' tests/cases/FREEZE.tsv > tests/cases/FREEZE.new || true
  for f in tests/cases/*/expected.stdout; do [ -f "$f" ] && printf 'file\t%s\t%s\n' "$(cat "$f")" "$f" >> tests/cases/FREEZE.new; done
  mv tests/cases/FREEZE.new tests/cases/FREEZE.tsv
  exit 0
fi
for f in $(git ls-tree -r --name-only "$1" tests/cases | grep expected.stdout); do
  grep -q "^file.*$f" <<<"$(git show "$1:tests/cases/FREEZE.tsv")" || { echo "freeze-check: $f not in manifest" >&2; exit 1; }
done
EOF
cat > "$r/scripts/docs/check.sh" <<'EOF'
#!/usr/bin/env bash
[ -z "${STUB_DOCS_FAIL:-}" ] || exit 1
exit 0
EOF
cat > "$r/scripts/ci/bootstrap-check.sh" <<'EOF'
#!/usr/bin/env bash
exit 0
EOF
cat > "$r/scripts/release/preflight.sh" <<'EOF'
#!/usr/bin/env bash
echo "$*" >> preflight.args
exit 0
EOF
chmod +x "$r/scripts/hosts/run.sh" "$r/scripts/release/"*.sh "$r/scripts/dev.sh" "$r/scripts/docs/check.sh" "$r/scripts/ci/bootstrap-check.sh"

g add -A
g commit -qm "init"
g branch -M main
g push -q -u origin main
g checkout -q -b dev
g push -q -u origin dev

ship="$r/scripts/release/ship.sh"

gh_runs() { printf '%s' "$2" > "$t/gh-state/runs-wf.$1.json"; }
dsha="$(g rev-parse dev)"
green_rel="[{\"headSha\":\"$dsha\",\"conclusion\":\"success\",\"url\":\"u1\"}]"
other="[{\"headSha\":\"deadbeef\",\"conclusion\":\"success\",\"url\":\"u2\"}]"
g checkout -q dev

# A0. cut requires green release.yml + ci.yml runs on dev's exact sha, and fails before any branching
no_branch() { [ "$(g rev-parse --abbrev-ref HEAD)" = dev ] && ! g rev-parse --verify -q release/0.5.6 >/dev/null; }
rm -f "$t"/gh-state/runs-wf.*
rc=0; out="$(cd "$r" && bash "$ship" cut 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "cut succeeded with no gate runs"
grep -q 'ship: FAILED cut at release-gates' <<<"$out" || fail "missing release-gates failure: $out"
grep -q 'ship.sh gates 0.5.6' <<<"$out" || fail "no hint to run gates: $out"
no_branch || fail "cut branched despite missing gates"
gh_runs release.yml "$green_rel"; gh_runs ci.yml "[]"
rc=0; out="$(cd "$r" && bash "$ship" cut 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] && grep -q 'no green ci.yml run' <<<"$out" || fail "cut passed with only release.yml green: $out"
no_branch || fail "cut branched with only release.yml green"
gh_runs ci.yml "$other"
rc=0; out="$(cd "$r" && bash "$ship" cut 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] && grep -q 'FAILED cut at release-gates' <<<"$out" || fail "cut accepted a green run of another commit: $out"
gh_runs ci.yml "$green_rel"; gh_runs release.yml "$other"
rc=0; out="$(cd "$r" && bash "$ship" cut 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] && grep -q 'no green release.yml dry run' <<<"$out" || fail "cut accepted release.yml of another commit: $out"
gh_runs release.yml "$green_rel"

# A1. gates dispatches both workflows on dev and refuses when dev != origin/dev
: > "$t/gh-state/calls.log"
out="$(cd "$r" && bash "$ship" gates 0.5.6 --rc 2 2>&1)" || fail "gates failed: $out"
grep -qx 'workflow run release.yml --ref dev -f dry_run=true -f version=0.5.6-rc.2' "$t/gh-state/calls.log" || fail "gates release.yml args: $(cat "$t/gh-state/calls.log")"
grep -qx 'workflow run ci.yml --ref dev' "$t/gh-state/calls.log" || fail "gates ci.yml args"
grep -q "next: once both runs are green on $(g rev-parse --short dev), run: bash scripts/release/ship.sh cut 0.5.6" <<<"$out" || fail "gates next line: $out"
g commit -q --allow-empty -m "local only"
: > "$t/gh-state/calls.log"
rc=0; out="$(cd "$r" && bash "$ship" gates 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "gates ran with dev != origin/dev"
! grep -q workflow "$t/gh-state/calls.log" || fail "gates dispatched with dev != origin/dev"
g reset -q --hard origin/dev

# A. cut refuses BEFORE branching when prerequisites fail, prints ship: FAILED, and leaves user on dev with no release branch
rc=0; out="$(cd "$r" && STUB_CUT_FAIL=1 bash "$ship" cut 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "cut succeeded despite failing prereqs"
grep -q 'ship: FAILED cut at cut-check' <<<"$out" || fail "missing FAILED line on cut prereq failure: $out"
[ "$(g rev-parse --abbrev-ref HEAD)" = "dev" ] || fail "cut left HEAD on $(g rev-parse --abbrev-ref HEAD), not dev"
! g rev-parse --verify -q "release/0.5.6" >/dev/null || fail "cut created release/0.5.6 despite failing prereq"

# A2. a step failing after cut.sh edited files: FAILED line, the branch and its edits are kept with a discard hint
rc=0; out="$(cd "$r" && STUB_DOCS_FAIL=1 bash "$ship" cut 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "cut succeeded when docs/check.sh failed"
grep -q 'ship: FAILED cut at docs-check' <<<"$out" || fail "missing FAILED line on docs-check: $out"
grep -q 'git checkout -f dev && git branch -D release/0.5.6' <<<"$out" || fail "missing discard hint: $out"
[ "$(g rev-parse --abbrev-ref HEAD)" = "release/0.5.6" ] || fail "cut moved off release/0.5.6 with edits in the tree"
g checkout -q -f dev && g branch -q -D release/0.5.6
[ -z "$(g status --porcelain)" ] || fail "tree not clean after discarding the cut: $(g status --porcelain)"

# B. dry-run refuses an un-cut branch (VERSION mismatch or no chore(release) commit)
g checkout -q -b release/0.5.6 dev
rc=0; out="$(cd "$r" && bash "$ship" dry-run 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "dry-run accepted un-cut branch"
grep -q 'ship: FAILED dry-run at verify-release-branch' <<<"$out" || fail "unexpected dry-run refusal: $out"
printf '0.5.6\n' > "$r/VERSION"
g commit -qam "not a release commit"
rc=0; out="$(cd "$r" && bash "$ship" dry-run 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "dry-run accepted branch without chore(release) commit"
grep -q 'no commit' <<<"$out" || fail "missing chore(release) error: $out"
g checkout -q dev
# cut refuses an existing release branch and leaves its commits alone
kept="$(g rev-parse release/0.5.6)"
rc=0; out="$(cd "$r" && bash "$ship" cut 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "cut reused an existing release/0.5.6"
grep -q 'release/0.5.6 already exists' <<<"$out" || fail "missing existing-branch refusal: $out"
[ "$(g rev-parse release/0.5.6)" = "$kept" ] || fail "cut moved or deleted an existing release/0.5.6"
g branch -D release/0.5.6 >/dev/null

# Valid cut succeeds, runs preflight --host wp1, and commits chore(release): 0.5.6
out="$(cd "$r" && bash "$ship" cut 0.5.6 2>&1)" || fail "valid cut failed: $out"
grep -qx -- '--host bt01' "$r/preflight.args" || fail "cut did not invoke preflight --host bt01: $(cat "$r/preflight.args")"
[ "$(g rev-parse --abbrev-ref HEAD)" = "release/0.5.6" ] || fail "not on release/0.5.6 after cut"

rm -f "$t"/gh-state/runs-wf.*
# B1. preview: runs the local gates, pushes release/0.5.6 without a PR, dispatches ci.yml and release.yml, prints both URLs
for s in check-authors:ci package:release bootstrap-fresh:ci; do
  n="${s%%:*}"; d="${s##*:}"
  printf '#!/usr/bin/env bash\necho "$*" >> "%s/%s.args"\nexit "${STUB_%s_FAIL:-0}"\n' "$t" "$n" "$(echo "$n" | tr a-z- A-Z_)" > "$r/scripts/$d/$n.sh"
  printf 'scripts/%s/%s.sh\n' "$d" "$n" >> "$r/.git/info/exclude"
done
chmod +x "$r/scripts/ci/check-authors.sh" "$r/scripts/ci/bootstrap-fresh.sh" "$r/scripts/release/package.sh"
: > "$t/gh-state/calls.log"
rc=0; out="$(cd "$r" && STUB_CHECK_AUTHORS_FAIL=1 bash "$ship" preview 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "preview ignored a failing check-authors"
grep -q 'ship: FAILED preview at check-authors' <<<"$out" || fail "missing FAILED line on preview gate: $out"
! grep -q workflow "$t/gh-state/calls.log" || fail "preview dispatched after a failed gate"
out="$(cd "$r" && bash "$ship" preview 0.5.6 2>&1)" || fail "preview failed: $out"
grep -qx 'release/0.5.6' "$t/check-authors.args" || fail "check-authors arg: $(cat "$t/check-authors.args")"
grep -qx 'check-tag v0.5.6' "$t/package.args" || fail "check-tag arg: $(cat "$t/package.args")"
grep -qx 'origin/main release/0.5.6' "$t/bootstrap-fresh.args" || fail "bootstrap-fresh args: $(cat "$t/bootstrap-fresh.args")"
grep -qx 'workflow run ci.yml --ref release/0.5.6' "$t/gh-state/calls.log" || fail "ci.yml not dispatched"
grep -qx 'workflow run release.yml --ref release/0.5.6 -f dry_run=true -f version=0.5.6-rc.1' "$t/gh-state/calls.log" || fail "release.yml not dispatched with dry_run/version"
! grep -q 'pr create' "$t/gh-state/calls.log" || fail "preview opened a PR"
[ "$(grep -c 'actions/runs/7' <<<"$out")" = 2 ] || fail "preview did not print both run URLs: $out"
grep -q 'ship.sh dry-run 0.5.6' <<<"$out" || fail "preview did not name the next step: $out"
git -C "$t/remote.git" rev-parse -q --verify refs/heads/release/0.5.6 >/dev/null || fail "preview did not push release/0.5.6"

# B2. dry-run pushes release/0.5.6 and opens PR without touching local main
echo "[]" > "$t/gh-state/pr-list.json"
out="$(cd "$r" && bash "$ship" dry-run 0.5.6 2>&1)" || fail "dry-run failed: $out"
grep -q 'https://github.com/example/bayan/pull/42' <<<"$out" || fail "dry-run did not print PR URL: $out"
[ "$(git -C "$t/remote.git" rev-parse refs/heads/main)" != "$(git -C "$t/remote.git" rev-parse refs/heads/release/0.5.6)" ] || fail "dry-run pushed directly to main"

# C. merge-release refuses non-green checks, then merges when green
echo '[{"number":42}]' > "$t/gh-state/pr-list.json"
echo '{"statusCheckRollup":[{"name":"laws","conclusion":"FAILURE"}]}' > "$t/gh-state/pr-view.json"
rc=0; out="$(cd "$r" && bash "$ship" merge-release 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "merge-release merged failing PR"
grep -q 'non-green checks' <<<"$out" || fail "missing non-green check message: $out"

refuse_merge() { # <rollup json> <expected message>
  echo "{\"statusCheckRollup\":$1}" > "$t/gh-state/pr-view.json"
  rc=0; out="$(cd "$r" && bash "$ship" merge-release 0.5.6 2>&1)" || rc=$?
  [ "$rc" -ne 0 ] || fail "merge-release merged with rollup $1"
  grep -q "$2" <<<"$out" || fail "merge-release with rollup $1: expected '$2' in: $out"
}
refuse_merge '[]' 'no status checks yet'
refuse_merge '[{"name":"laws","conclusion":"","status":"IN_PROGRESS"}]' 'laws: IN_PROGRESS'
refuse_merge '[{"name":"laws","conclusion":"","status":""}]' 'laws: PENDING'
refuse_merge '[{"context":"ext","state":"PENDING"}]' 'ext: PENDING'
refuse_merge '[{"name":"a","conclusion":"SUCCESS"},{"name":"b","conclusion":"CANCELLED"}]' 'b: CANCELLED'
echo '{"statusCheckRollup":[{"name":"laws","conclusion":"SUCCESS"},{"name":"draft","conclusion":"SKIPPED"},{"name":"n","conclusion":"NEUTRAL"},{"context":"ext","state":"SUCCESS"}]}' > "$t/gh-state/pr-view.json"
export GH_MERGE_REPO="$t/remote.git" GH_MERGE_HEAD="$r" GH_MERGE_VER="0.5.6"
# C2. head lookup: neither release/X nor chore/release-X open -> error lists both; --pr must name an open PR into main
echo '[]' > "$t/gh-state/pr-list.json"
rc=0; out="$(cd "$r" && bash "$ship" merge-release 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "merge-release merged with no PR"
grep -q 'release/0.5.6, chore/release-0.5.6' <<<"$out" || fail "missing looked-for heads in: $out"
rc=0; out="$(cd "$r" && bash "$ship" merge-release 0.5.6 --pr 99 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "merge-release accepted --pr 99 with no such open PR"
grep -q 'PR #99 is not an open PR' <<<"$out" || fail "missing --pr refusal: $out"
rc=0; out="$(cd "$r" && bash "$ship" merge-release 0.5.6 --pr x 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "merge-release accepted --pr x"
# the PR head is chore/release-0.5.6 (as for 0.5.6 itself); local main exists, is behind, and is not checked out
echo '[{"number":43}]' > "$t/gh-state/pr-list.chore_release-0.5.6.json"
start_branch="$(g rev-parse --abbrev-ref HEAD)"
out="$(cd "$r" && bash "$ship" merge-release 0.5.6 2>&1)" || fail "merge-release failed on green PR with a chore/release head: $out"
grep -q '^pr merge 43 ' "$t/gh-state/calls.log" || fail "merge-release did not merge PR #43: $(tail -n 3 "$t/gh-state/calls.log")"
rm -f "$t/gh-state/pr-list.chore_release-0.5.6.json"
[ "$(g rev-parse --abbrev-ref HEAD)" = "$start_branch" ] || fail "merge-release switched the checked-out branch"
[ "$(g rev-parse main)" = "$(g rev-parse origin/main)" ] || fail "merge-release did not fast-forward local main"
[ "$(g show origin/main:VERSION | tr -d '[:space:]')" = "0.5.6" ] || fail "origin/main VERSION is not 0.5.6 after merge-release"

# D0. tag refuses a local main that diverged from origin/main, and never leaves the user's branch
good_main="$(g rev-parse main)"
g update-ref refs/heads/main "$(g commit-tree -p dev -m diverged 'dev^{tree}')"
rc=0; out="$(cd "$r" && bash "$ship" tag 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "tag accepted a diverged local main"
grep -q 'not an ancestor of origin/main' <<<"$out" || fail "missing diverged-main refusal: $out"
g update-ref refs/heads/main "$(g rev-parse origin/main^1)"
# D. tag refuses when no green dry-run exists for origin/main's tree (from a non-main checkout; a lagging local main is fast-forwarded)
echo '[]' > "$t/gh-state/runs.json"
rc=0; out="$(cd "$r" && bash "$ship" tag 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "tag succeeded with no green dry run"
grep -q 'no successful release.yml dry run' <<<"$out" || fail "missing dry-run refusal: $out"

# E. next-dev refuses before tag exists
rc=0; out="$(cd "$r" && bash "$ship" next-dev 0.5.7 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "next-dev succeeded before release was tagged"
grep -q 'does not exist' <<<"$out" || fail "missing untagged refusal in next-dev: $out"

# D2. tag succeeds when a green dry run matches main's tree, and refuses a duplicate tag
main_sha="$(g rev-parse origin/main)"
other_sha="$(g rev-parse origin/main^1)"
[ "$(g rev-parse main)" = "$main_sha" ] || fail "tag did not fast-forward local main"
refuse_tag() { # <runs json> <why>
  printf '%s\n' "$1" > "$t/gh-state/runs.json"
  rc=0; out="$(cd "$r" && bash "$ship" tag 0.5.6 2>&1)" || rc=$?
  [ "$rc" -ne 0 ] || fail "tag succeeded with $2"
  grep -q 'no successful release.yml dry run' <<<"$out" || fail "tag with $2: missing refusal: $out"
}
refuse_tag "[{\"databaseId\":1,\"headSha\":\"$other_sha\",\"conclusion\":\"success\",\"event\":\"pull_request\"}]" "a green run on another tree"
refuse_tag "[{\"databaseId\":2,\"headSha\":\"$main_sha\",\"conclusion\":\"success\",\"event\":\"push\"}]" "a push-event run"
refuse_tag "[{\"databaseId\":3,\"headSha\":\"$main_sha\",\"conclusion\":\"failure\",\"event\":\"pull_request\"}]" "a failed run"
refuse_tag "[{\"databaseId\":4,\"headSha\":\"$main_sha\",\"conclusion\":\"\",\"event\":\"workflow_dispatch\"}]" "a pending run"
! g rev-parse -q --verify refs/tags/v0.5.6 >/dev/null || fail "a refused tag left v0.5.6 behind"
printf '[{"databaseId":999,"headSha":"%s","conclusion":"success","event":"pull_request","url":"https://github.com/example/bayan/actions/runs/999"}]\n' "$main_sha" > "$t/gh-state/runs.json"
out="$(cd "$r" && bash "$ship" tag 0.5.6 2>&1)" || fail "tag failed despite green dry run: $out"
grep -q 'trusted dry run: run #999' <<<"$out" || fail "tag did not print trusted run: $out"
[ "$(g rev-parse 'v0.5.6^{commit}')" = "$main_sha" ] || fail "tag v0.5.6 is not on origin/main"
[ "$(g cat-file -t v0.5.6)" = commit ] || fail "tag v0.5.6 is not lightweight (an annotated tag hides the merge commit's Verified badge on GitHub)"
[ "$(g rev-parse --abbrev-ref HEAD)" = "$start_branch" ] || fail "tag switched the checked-out branch"

rc=0; out="$(cd "$r" && bash "$ship" tag 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "tag succeeded when v0.5.6 already exists"
grep -q 'already exists' <<<"$out" || fail "missing duplicate tag error: $out"

# E2. next-dev succeeds once v0.5.6 is tagged on origin/main: start / expected output / bootstrap commits (golden-commit-check accepts them)
subjects() { g log --format=%s "$1"; }
out="$(cd "$r" && STUB_EXPECTED=1 STUB_REGEN_BOOT=one bash "$ship" next-dev 0.5.7 2>&1)" || fail "next-dev failed after tag: $out"
[ "$(tr -d '[:space:]' < "$r/VERSION")" = "0.5.7-dev" ] || fail "next-dev did not bump VERSION to 0.5.7-dev"
[ "$(subjects HEAD | sed -n 1p)" = "chore(bootstrap): regenerate for 0.5.7-dev" ] || fail "last commit: $(subjects HEAD | sed -n 1p)"
start_sha="$(g log -1 --format=%h --grep='^chore: start 0.5.7-dev$')"
[ "$(subjects HEAD | sed -n 2p)" = "test: expected output for 0.5.7-dev (cause: $(g rev-parse --short=12 "$start_sha"))" ] || fail "expected-output commit: $(subjects HEAD | sed -n 2p)"
[ "$(subjects HEAD | sed -n 3p)" = "chore: start 0.5.7-dev" ] || fail "start commit: $(subjects HEAD | sed -n 3p)"
[ "$(g show --format= --name-only HEAD)" = "bootstrap/bayan.c" ] || fail "bootstrap commit files: $(g show --format= --name-only HEAD)"
[ "$(g show --format= --name-only HEAD~1 | sort | tr '\n' ' ')" = "tests/cases/FREEZE.tsv tests/cases/x/expected.stdout " ] || fail "expected commit files: $(g show --format= --name-only HEAD~1)"
grep -qx VERSION <<<"$(g show --format= --name-only HEAD~2)" || fail "start commit lacks VERSION"
! grep -Eq '^(bootstrap/|tests/cases/)' <<<"$(g show --format= --name-only HEAD~2)" || fail "start commit holds expected or bootstrap files"
[ "$(g rev-parse origin/dev)" = "$(g rev-parse HEAD)" ] || fail "next-dev did not push dev"
[ ! -e "$t/hosts.args" ] || fail "a local regen invoked the host runner"

# E3. with PRE_PUSH_HOST set, the regeneration runs on that host
out="$(cd "$r" && PRE_PUSH_HOST=h1 bash "$ship" next-dev 0.5.8 2>&1)" || fail "next-dev with a host failed: $out"
grep -qx -- "--host h1 --worktree $r --commit chore(bootstrap): regenerate for 0.5.8-dev regen" "$t/hosts.args" || fail "host regen args: $(cat "$t/hosts.args")"
[ "$(subjects HEAD | sed -n 1p)" = "chore(bootstrap): regenerate (host stub)" ] || fail "host regen commit missing: $(subjects HEAD | sed -n 1p)"
[ "$(subjects HEAD | sed -n 2p)" = "chore: start 0.5.8-dev" ] || fail "no expected-output commit expected, got: $(subjects HEAD | sed -n 2p)"

# E4. a regeneration with no change commits an empty commit with the Bootstrap-unchanged trailer
out="$(cd "$r" && bash "$ship" next-dev 0.5.9 2>&1)" || fail "next-dev (unchanged regen) failed: $out"
grep -Eqx 'Bootstrap-unchanged: [0-9a-f]{7,40}' <<<"$(g log -1 --format=%B)" || fail "missing Bootstrap-unchanged trailer: $(g log -1 --format=%B)"
[ -z "$(g show --format= --name-only HEAD)" ] || fail "unchanged-regen commit is not empty"

# E5. a merge conflict in `merge main` stops there, before next-dev.sh
printf 'dev side\n' > "$r/CHANGELOG.md"; g commit -qam "dev edits changelog"; g push -q origin dev
c2="$t/c2"; git clone -q "$t/remote.git" "$c2"
printf 'main side\n' > "$c2/CHANGELOG.md"
git -C "$c2" -c user.name=t -c user.email=t@t -c commit.gpgsign=false -c tag.gpgsign=false commit -qam "main edits changelog"
git -C "$c2" -c user.name=t -c user.email=t@t -c tag.gpgsign=false tag -fa v0.5.6 -m moved
git -C "$c2" push -q origin main && git -C "$c2" push -q -f origin v0.5.6
g tag -d v0.5.6 >/dev/null
before="$(g rev-parse HEAD)"
rc=0; out="$(cd "$r" && bash "$ship" next-dev 0.6.0 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "next-dev continued past a merge conflict"
grep -q 'ship: FAILED next-dev at merge-main' <<<"$out" || fail "missing merge-main failure line: $out"
[ "$(g rev-parse HEAD)" = "$before" ] || fail "conflicting merge left dev moved"
[ "$(tr -d '[:space:]' < "$r/VERSION")" = "0.5.9-dev" ] || fail "next-dev.sh ran after a merge conflict"

echo "ship.test: ok"

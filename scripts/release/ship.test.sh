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
        emit_json "$(cat "$state/pr-list.json" 2>/dev/null || echo "[]")"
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
    # gh workflow run ...
    exit 0
    ;;
  run)
    act="${1:-}"; shift || true
    case "$act" in
      list)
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
export GH_STUB_STATE="$t/gh-state"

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
EOF
cat > "$r/scripts/dev.sh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
echo "regen" > bootstrap.stamp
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
chmod +x "$r/scripts/release/"*.sh "$r/scripts/dev.sh" "$r/scripts/docs/check.sh" "$r/scripts/ci/bootstrap-check.sh"

g add -A
g commit -qm "init"
g branch -M main
g push -q -u origin main
g checkout -q -b dev
g push -q -u origin dev

ship="$r/scripts/release/ship.sh"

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
rm -f "$r/bootstrap.stamp"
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
grep -qx -- '--host wp1' "$r/preflight.args" || fail "cut did not invoke preflight --host wp1: $(cat "$r/preflight.args")"
[ "$(g rev-parse --abbrev-ref HEAD)" = "release/0.5.6" ] || fail "not on release/0.5.6 after cut"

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
out="$(cd "$r" && bash "$ship" merge-release 0.5.6 2>&1)" || fail "merge-release failed on green PR: $out"
[ "$(g rev-parse --abbrev-ref HEAD)" = "main" ] || fail "merge-release did not leave HEAD on main"
[ "$(tr -d '[:space:]' < "$r/VERSION")" = "0.5.6" ] || fail "main VERSION is not 0.5.6 after merge-release"

# D. tag refuses when no green dry-run exists for main's tree
echo '[]' > "$t/gh-state/runs.json"
rc=0; out="$(cd "$r" && bash "$ship" tag 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "tag succeeded with no green dry run"
grep -q 'no successful release.yml dry run' <<<"$out" || fail "missing dry-run refusal: $out"

# E. next-dev refuses before tag exists
rc=0; out="$(cd "$r" && bash "$ship" next-dev 0.5.7 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "next-dev succeeded before release was tagged"
grep -q 'does not exist' <<<"$out" || fail "missing untagged refusal in next-dev: $out"

# D2. tag succeeds when a green dry run matches main's tree, and refuses a duplicate tag
main_sha="$(g rev-parse HEAD)"
other_sha="$(g rev-parse HEAD^1)"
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

rc=0; out="$(cd "$r" && bash "$ship" tag 0.5.6 2>&1)" || rc=$?
[ "$rc" -ne 0 ] || fail "tag succeeded when v0.5.6 already exists"
grep -q 'already exists' <<<"$out" || fail "missing duplicate tag error: $out"

# E2. next-dev succeeds once v0.5.6 is tagged on origin/main
out="$(cd "$r" && bash "$ship" next-dev 0.5.7 2>&1)" || fail "next-dev failed after tag: $out"
[ "$(tr -d '[:space:]' < "$r/VERSION")" = "0.5.7-dev" ] || fail "next-dev did not bump VERSION to 0.5.7-dev"

echo "ship.test: ok"

#!/usr/bin/env bash
# Tests scripts/ci/changes.sh (spec 039 R3, plan 024 step 4): docs-only classification, non-docs paths, non-PR events,
# git three-dot diffs, fail-closed error handling, and usage exits.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
s="$root/scripts/ci/changes.sh"
mkdir -p "$root/tmp"
tmp="$(mktemp -d "$root/tmp/changes-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

# Usage errors exit 2.
for args in "" "only-one" "a b c" "--bogus" "--stdin extra" "--event"; do
  rc=0
  # shellcheck disable=SC2086
  "$BASH" "$s" $args > /dev/null 2>&1 || rc=$?
  [ "$rc" = 2 ] || fail "bad args '$args' exited $rc, not 2"
done

check_stdin() {
  local name="$1" want="$2" input="$3" got
  got="$(printf '%b' "$input" | "$BASH" "$s" --stdin)" || fail "$name exited non-zero"
  [ "$got" = "docs_only=$want" ] || fail "$name: got '$got', want 'docs_only=$want'"
}

# Docs-only sets
check_stdin "single-doc" true "docs/bayan-spec.md\n"
check_stdin "nested-doc" true "docs/plans/2026-12-29-063-release-0510-roadmap.md\ndocs/progress-log.d/2026-12-29-x.md\n"
check_stdin "readme" true "README.md\n"
check_stdin "changelog" true "CHANGELOG.md\n"
check_stdin "all-doc-types" true "docs/a.md\nREADME.md\nCHANGELOG.md\n"
check_stdin "dots-in-filename" true "docs/release-0.5..0.6.md\n"
check_stdin "crlf-doc" true "docs/a.md\r\nREADME.md\r\n"

# Non-docs sets
check_stdin "empty" false ""
check_stdin "blank-lines" false "\n\n"
check_stdin "site" false "site/build.sh\n"
check_stdin "src" false "src/driver/main.byn\n"
check_stdin "scripts" false "scripts/ci/changes.sh\n"
check_stdin "github" false ".github/workflows/ci.yml\n"
check_stdin "tests" false "tests/cases/run/a.byn\n"
check_stdin "lib" false "lib/std/io/io.byn\n"
check_stdin "runtime" false "runtime/bayan-rt.c\n"
check_stdin "version" false "VERSION\n"
check_stdin "changelog-d" false "changelog.d/2026-12-29-x.md\n"
check_stdin "docs-prefix-sibling" false "docs-extra/note.md\n"
check_stdin "dotdot-escape" false "docs/../src/main.byn\n"
check_stdin "mixed-doc-and-src" false "docs/a.md\nsrc/driver/main.byn\n"
check_stdin "mixed-readme-and-site" false "README.md\nsite/index.html\n"

# Non-PR events always return docs_only=false.
for ev in push workflow_dispatch schedule; do
  got="$(printf 'docs/a.md\n' | "$BASH" "$s" --event "$ev" --stdin)"
  [ "$got" = "docs_only=false" ] || fail "event $ev (--stdin): got '$got', want docs_only=false"
  got="$("$BASH" "$s" --event "$ev")"
  [ "$got" = "docs_only=false" ] || fail "event $ev (no refs): got '$got', want docs_only=false"
done

# Real git diff tests in an isolated scratch repo (never reads the checkout's .git).
export GIT_CEILING_DIRECTORIES="$tmp"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
repo="$tmp/repo"
mkdir -p "$repo/docs" "$repo/src" "$repo/site"
git -C "$repo" init -q -b main
printf 'hello\n' > "$repo/README.md"
printf 'fn main() {}\n' > "$repo/src/main.byn"
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null add -A
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m "base"
base="$(git -C "$repo" rev-parse HEAD)"

# Docs-only PR branch
git -C "$repo" checkout -q -b docs-pr
printf '# note\n' > "$repo/docs/note.md"
printf 'updated\n' >> "$repo/README.md"
printf '# log\n' > "$repo/CHANGELOG.md"
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null add -A
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m "docs: update"
docs_head="$(git -C "$repo" rev-parse HEAD)"

got="$(cd "$repo" && "$BASH" "$s" --event pull_request "$base" "$docs_head")"
[ "$got" = "docs_only=true" ] || fail "git docs PR: got '$got', want docs_only=true"

got="$(cd "$repo" && "$BASH" "$s" --event push "$base" "$docs_head")"
[ "$got" = "docs_only=false" ] || fail "git docs push: got '$got', want docs_only=false"

# Base advances with a src/ change; three-dot diff still classifies docs-pr as docs_only=true.
git -C "$repo" checkout -q main
printf '// base change\n' >> "$repo/src/main.byn"
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null add -A
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m "feat: base move"
moved_base="$(git -C "$repo" rev-parse HEAD)"

got="$(cd "$repo" && "$BASH" "$s" --event pull_request "$moved_base" "$docs_head")"
[ "$got" = "docs_only=true" ] || fail "git docs PR after base move: got '$got', want docs_only=true"

# Code PR branch (touches both docs and src)
git -C "$repo" checkout -q -b code-pr "$moved_base"
mkdir -p "$repo/docs"
printf '# note 2\n' > "$repo/docs/note2.md"
printf '// code change\n' >> "$repo/src/main.byn"
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null add -A
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m "feat: code"
code_head="$(git -C "$repo" rev-parse HEAD)"

got="$(cd "$repo" && "$BASH" "$s" --event pull_request "$moved_base" "$code_head")"
[ "$got" = "docs_only=false" ] || fail "git code PR: got '$got', want docs_only=false"

# Site PR branch is not docs-only
git -C "$repo" checkout -q -b site-pr "$moved_base"
mkdir -p "$repo/site"
printf 'hi\n' > "$repo/site/page.html"
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null add -A
git -C "$repo" -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q -m "docs: site"
site_head="$(git -C "$repo" rev-parse HEAD)"

got="$(cd "$repo" && "$BASH" "$s" --event pull_request "$moved_base" "$site_head")"
[ "$got" = "docs_only=false" ] || fail "git site PR: got '$got', want docs_only=false"

# Missing/unknown SHA fails closed to docs_only=false
got="$(cd "$repo" && "$BASH" "$s" --event pull_request "$moved_base" "deadbeefdeadbeefdeadbeefdeadbeefdeadbeef" 2>/dev/null)"
[ "$got" = "docs_only=false" ] || fail "bad sha: got '$got', want docs_only=false"

echo "changes.test: ok"

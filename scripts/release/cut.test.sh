#!/usr/bin/env bash
# cut.sh and next-dev.sh on a fixture git repo (scripts/docs/test-fixture.sh, tagged v1.0.0 and v1.2.2): the version
# and headers set, the CHANGELOG section with the revisions added and the status rows changed since v1.2.2, check.sh
# passing after each, no commit or tag made, refusals.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
t="$root/tmp/release-cut-test"
rm -rf "$t" && mkdir -p "$t"
trap 'rm -rf "$t"' EXIT
export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1  # git never reaches the checkout's .git or the machine's config (020 wp1 undeclared)
. "$root/scripts/docs/test-fixture.sh"
docs_fixture "$t/repo"
r="$t/repo"; cut="$r/scripts/release/cut.sh"; nd="$r/scripts/release/next-dev.sh"
fail() { echo "FAIL: $1" >&2; exit 1; }
g() { git -C "$r" -c user.name=test -c user.email=test@example.invalid -c commit.gpgsign=false -c tag.gpgsign=false -c core.hooksPath=/dev/null "$@"; }
commit() { g add -A && g commit -qm "$1"; }
check() { bash "$r/scripts/docs/check.sh" || fail "check.sh fails after $1"; }

g init -q -b fixture
mv "$r/docs/revisions/0002-second.md" "$t/0002-second.md"   # added between v1.0.0 and v1.2.2: a cut must not list it
commit one && g tag v1.0.0
mv "$t/0002-second.md" "$r/docs/revisions/0002-second.md"
printf '# The Bayān Manifesto\n\nVersion: 1.2.2 (matches `bayan --version`)\n\nEdition 1 · January 2027 · updated against the Bayān specification (revisions 0001–0002) and self-hosted compiler 1.2.2\n' > "$r/docs/manifesto/bayan-manifesto.md"
bash "$r/scripts/release/set-version.sh" 1.2.2 >/dev/null
commit "release 1.2.2"
# Like main's merge commits: v1.2.2 sits on a child of the release point that the working branch never descends from.
g checkout -q --detach && g commit -q --allow-empty -m "Merge branch 'fixture'" && g tag v1.2.2 && g checkout -q fixture
! g merge-base --is-ancestor v1.2.2 HEAD || fail "fixture: v1.2.2 is an ancestor of HEAD"

# The roadmap's dated line (docs/RELEASING.md step 1), on the previous tag's date: cut.sh refuses an older one.
tagdate="$(g log -1 --format=%cs v1.2.2)"
printf '# docs/bayan-roadmap.md\n\nVersion: 1.2.3-dev (matches `bayan --version`)\n\nState of `dev` at %s, %s. Kept live.\n' \
  "$(g rev-parse --short HEAD)" "$tagdate" > "$r/docs/bayan-roadmap.md"

out="$(bash "$nd" 1.2.3)"
grep -qx "changed VERSION" <<<"$out" || fail "next-dev output: $out"
[ "$(cat "$r/VERSION")" = 1.2.3-dev ] || fail "next-dev VERSION: $(cat "$r/VERSION")"
grep -qx 'Version: 1.2.3-dev (matches `bayan --version`)' "$r/docs/STATUS.md" || fail "next-dev STATUS header"
check next-dev
commit "1.2.3-dev"

# A minor bump renames the status tags to the new major.minor (check.sh (e)), on a copy (under $t) so the cut below sees 1.2.3-dev.
m="$t/minor"; cp -R "$r" "$m"
printf 'a (not in 1.2) b (partial in 1.2, x)\n' >> "$m/docs/bayan-spec.md"
printf 'c (not in 1.2)\n' >> "$m/docs/bayan-style.md"
out="$(bash "$m/scripts/release/next-dev.sh" 1.3.0)"
grep -qx "changed docs/bayan-spec.md" <<<"$out" || fail "minor next-dev did not name the spec: $out"
grep -qx 'a (not in 1.3) b (partial in 1.3, x)' "$m/docs/bayan-spec.md" || fail "spec tags: $(tail -n 1 "$m/docs/bayan-spec.md")"
grep -qx 'c (not in 1.3)' "$m/docs/bayan-style.md" || fail "style tags: $(tail -n 1 "$m/docs/bayan-style.md")"
bash "$m/scripts/docs/check.sh" || fail "check.sh fails after a minor next-dev"

printf '# 0003 — Third\n\nStatus: done\nRelease: 1.2.3\nSources: none recorded\n' > "$r/docs/revisions/0003-third.md"
printf '0003-third.md\n' >> "$r/docs/bayan-feature-history.md"
printf 'edited\n' >> "$r/docs/revisions/0001-first.md"
sed -i.bak 's/| units | SPEC | spec-only | none |/| units | SPEC | built | `a.cs:1` |\n| `x` | SPEC | proposed | none |/' "$r/docs/STATUS.md"
rm "$r/docs/STATUS.md.bak"
# Files that may keep the previous -dev version: history, and the bootstrap that land.sh regenerates after the cut.
for f in docs/bayan-progress-log.md docs/decisions/2026-01-01-001-answered-questions.md docs/plans/p.md docs/specs/s/s.md docs/revisions/r.txt docs/handoffs/h.md scripts/cleanup/c.sh work/todo.md bootstrap/bayan.c; do
  mkdir -p "$r/$(dirname "$f")"; printf 'was 1.2.3-dev\n' > "$r/$f"
  case "$f" in *.md) printf 'Status: done\nRelease: 1.2.2\nSources: none recorded\n' >> "$r/$f" ;; esac   # record headers (check.sh (h))
done
sed -i.bak 's/^Status: done$/Status: in progress/' "$r/docs/specs/001-first/001-spec.md"   # the cut regenerates the spec index
rm "$r/docs/specs/001-first/001-spec.md.bak"
commit "work"
head="$(g rev-parse HEAD)"

# A tracked file that still says the previous -dev version stops the cut before anything changes, naming the file, and
# again on a rerun.
printf 'version 1.2.3-dev\n' > "$r/stray.txt"; g add stray.txt
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a leftover 1.2.3-dev"
grep -q "still contain 1.2.3-dev" <<<"$out" || fail "no leftover message: $out"
grep -qx "stray.txt" <<<"$out" || fail "leftover file not named: $out"
grep -q '^## \[1.2.3\]' "$r/CHANGELOG.md" && fail "a refused cut wrote the CHANGELOG section"
[ "$(cat "$r/VERSION")" = 1.2.3-dev ] || fail "a refused cut bumped VERSION: $(cat "$r/VERSION")"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "a second cut accepted the leftover 1.2.3-dev"
grep -qx "stray.txt" <<<"$out" || fail "second cut did not name the leftover: $out"
g rm -qf stray.txt; g checkout -q HEAD -- . ; g clean -qfd -- . 2>/dev/null || true
printf 'body still says 1.2.3-dev\n' >> "$r/docs/bayan-spec.md"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a 1.2.3-dev body line in a header doc"
grep -qx "docs/bayan-spec.md" <<<"$out" || fail "header doc with a leftover body line not named: $out"
[ "$(cat "$r/VERSION")" = 1.2.3-dev ] || fail "a refused cut (header body) bumped VERSION: $(cat "$r/VERSION")"
g checkout -q HEAD -- .
[ "$(cat "$r/VERSION")" = 1.2.3-dev ] || fail "fixture not restored after the refused cut: $(cat "$r/VERSION")"

# A roadmap dated before the previous release, or without its dated line, stops the cut before anything changes.
cp "$r/VERSION" "$t/VERSION"; cp "$r/CHANGELOG.md" "$t/CHANGELOG"
printf '# docs/bayan-roadmap.md\n\nVersion: 1.2.3-dev (matches `bayan --version`)\n\nState of `dev` at %s, 2000-01-01. Kept live.\n' \
  "$(g rev-parse --short HEAD)" > "$r/docs/bayan-roadmap.md"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a roadmap dated before v1.2.2"
grep -q "docs/bayan-roadmap.md is dated 2000-01-01, before v1.2.2 ($tagdate)" <<<"$out" || fail "no stale-roadmap message: $out"
cmp -s "$t/VERSION" "$r/VERSION" || fail "a stale-roadmap refusal changed VERSION"
cmp -s "$t/CHANGELOG" "$r/CHANGELOG.md" || fail "a stale-roadmap refusal changed CHANGELOG.md"
printf '# docs/bayan-roadmap.md\n\nVersion: 1.2.3-dev (matches `bayan --version`)\n\nNo dated line.\n' > "$r/docs/bayan-roadmap.md"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a roadmap without its dated line"
grep -q 'State of `dev` at <sha>, <YYYY-MM-DD>.' <<<"$out" || fail "no undated-roadmap message: $out"
cmp -s "$t/VERSION" "$r/VERSION" || fail "an undated-roadmap refusal changed VERSION"
g checkout -q HEAD -- docs/bayan-roadmap.md

# Site pages that still name the previous release stop the cut before anything changes; matching ones let it through.
mkdir -p "$r/site/content"
install_page() {  # <lede version> <archive version> <--version sample>
  printf '<p class="lede">The current release is Bayan %s, a prerelease.</p>\ntar -xzf bayan-%s-macos-arm64.tar.gz\n<p>prints <code>bayan %s</code>.</p>\n' "$1" "$2" "$3" > "$r/site/content/install.page"
}
printf '◆ bayan       1.2.3\n' > "$r/site/content/ref-cli.page"
install_page 1.2.2 1.2.3 1.2.3
printf "title: What's new in 1.2.3\n" > "$r/site/content/whats-new.page"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted an install page naming 1.2.2"
grep -qF "site/content/install.page does not say 'The current release is Bayan 1.2.3,'" <<<"$out" || fail "no stale-install-page message: $out"
cmp -s "$t/VERSION" "$r/VERSION" || fail "a stale-site refusal changed VERSION"
# The derived samples: stale archive names, a stale --version line, a stale doctor line and a missing sample each stop the cut.
install_page 1.2.3 1.2.2 1.2.3
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted archive names for 1.2.2"
grep -qF "site/content/install.page archive names" <<<"$out" || fail "no stale-archive message: $out"
install_page 1.2.3 1.2.3 1.2.2
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a --version sample of 1.2.2"
grep -qF "site/content/install.page --version sample" <<<"$out" || fail "no stale-version-sample message: $out"
printf '<p class="lede">The current release is Bayan 1.2.3, a prerelease.</p>\n' > "$r/site/content/install.page"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted an install page with no samples"
grep -qF "site/content/install.page has no archive names" <<<"$out" || fail "no missing-sample message: $out"
install_page 1.2.3 1.2.3 1.2.3
printf '◆ bayan       1.2.2\n' > "$r/site/content/ref-cli.page"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a ref-cli doctor sample of 1.2.2"
grep -qF "site/content/ref-cli.page doctor sample" <<<"$out" || fail "no stale-doctor-sample message: $out"
printf '◆ bayan       1.2.3\n' > "$r/site/content/ref-cli.page"
cmp -s "$t/VERSION" "$r/VERSION" || fail "a stale-sample refusal changed VERSION"
printf "title: What's new in 1.2.2\n" > "$r/site/content/whats-new.page"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a whats-new page titled 1.2.2"
grep -qF "site/content/whats-new.page is not titled 'What's new in 1.2.3'" <<<"$out" || fail "no stale-whats-new message: $out"
cmp -s "$t/CHANGELOG" "$r/CHANGELOG.md" || fail "a stale-site refusal changed CHANGELOG.md"
printf "title: What's new in 1.2.3\n" > "$r/site/content/whats-new.page"
# A missing page with site/content present stops the cut too: a moved or renamed page does not turn its check off.
mv "$r/site/content/install.page" "$t/install.page"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a site/content without install.page"
grep -qF "site/content/install.page is missing" <<<"$out" || fail "no missing-install-page message: $out"
cmp -s "$t/VERSION" "$r/VERSION" || fail "a missing-page refusal changed VERSION"
cmp -s "$t/CHANGELOG" "$r/CHANGELOG.md" || fail "a missing-page refusal changed CHANGELOG.md"
mv "$t/install.page" "$r/site/content/install.page"
mv "$r/site/content/ref-cli.page" "$t/ref-cli.page"
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a site/content without ref-cli.page"
grep -qF "site/content/ref-cli.page is missing" <<<"$out" || fail "no missing-ref-cli-page message: $out"
mv "$t/ref-cli.page" "$r/site/content/ref-cli.page"

# --check runs only the refusals and edits nothing.
printf "title: What's new in 1.2.2\n" > "$r/site/content/whats-new.page"
out="$(bash "$cut" --check 1.2.3 2>&1)" && fail "--check accepted a stale whats-new.page"
grep -qF "site/content/whats-new.page is not titled 'What's new in 1.2.3'" <<<"$out" || fail "--check stale message: $out"
printf "title: What's new in 1.2.3\n" > "$r/site/content/whats-new.page"
# The release summary (docs/RELEASING.md step 1): missing, then without text under a heading, then complete.
summary() { mkdir -p "$r/changelog.d"; printf 'Mostly fixes.\n\n### Highlights\n- a new thing\n\n### Before you upgrade\n%s\n### Known limits\n- none known\n' "$1" > "$r/changelog.d/summary.md"; }
out="$(bash "$cut" --check 1.2.3 2>&1)" && fail "--check accepted a release without a summary"
grep -qF "changelog.d/summary.md is missing" <<<"$out" || fail "no missing-summary message: $out"
summary ''
out="$(bash "$cut" 1.2.3 2>&1)" && fail "cut accepted a summary with an empty section"
grep -qF "changelog.d/summary.md has no '### Before you upgrade' section with text" <<<"$out" || fail "no empty-section message: $out"
cmp -s "$t/VERSION" "$r/VERSION" || fail "a cut refused for its summary changed VERSION"
summary $'Nothing.\n'
# Grammar & manifesto gate: manifesto compiler version must match target version, and non-mechanical edits to
# docs/bayan-grammar.md or docs/manifesto/bayan-manifesto.md require explicit approval.
out="$(bash "$cut" --check 1.2.3 2>&1)" && fail "--check accepted a manifesto naming self-hosted compiler 1.2.2"
grep -qF "docs/manifesto/bayan-manifesto.md names self-hosted compiler 1.2.2, not 1.2.3" <<<"$out" || fail "no stale-manifesto message: $out"
printf '# The Bayān Manifesto\n\nVersion: 1.2.3-dev (matches `bayan --version`)\n\nNo edition line.\n' > "$r/docs/manifesto/bayan-manifesto.md"
out="$(bash "$cut" --check 1.2.3 2>&1)" && fail "--check accepted a manifesto without its updated-against line"
grep -qF "has no 'updated against ... self-hosted compiler <X.Y.Z>' line" <<<"$out" || fail "no missing-manifesto-line message: $out"
printf '# The Bayān Manifesto\n\nVersion: 1.2.3-dev (matches `bayan --version`)\n\nEdition 1 · January 2027 · updated against the Bayān specification (revisions 0001–0003) and self-hosted compiler 1.2.3\n' > "$r/docs/manifesto/bayan-manifesto.md"
out="$(bash "$cut" --check 1.2.3 2>&1)" && fail "--check accepted unapproved manifesto edit"
grep -qF "docs/manifesto/bayan-manifesto.md changed since v1.2.2; owner approval is required" <<<"$out" || fail "no manifesto-approval message: $out"
printf 'extra grammar rule\n' >> "$r/docs/bayan-grammar.md"
out="$(bash "$cut" --check 1.2.3 2>&1)" && fail "--check accepted unapproved grammar and manifesto edits"
grep -qF "docs/bayan-grammar.md, docs/manifesto/bayan-manifesto.md changed since v1.2.2; owner approval is required" <<<"$out" || fail "no grammar+manifesto-approval message: $out"
cmp -s "$t/VERSION" "$r/VERSION" || fail "a grammar/manifesto refusal changed VERSION"
cmp -s "$t/CHANGELOG" "$r/CHANGELOG.md" || fail "a grammar/manifesto refusal changed CHANGELOG.md"
# Both --grammar-manifesto-approved and BAYAN_GRAMMAR_MANIFESTO_APPROVED=1 allow the approved edits through.
out="$(bash "$cut" --check --grammar-manifesto-approved 1.2.3 2>&1)" || fail "--check --grammar-manifesto-approved failed: $out"
out="$(BAYAN_GRAMMAR_MANIFESTO_APPROVED=1 bash "$cut" --check 1.2.3 2>&1)" || fail "BAYAN_GRAMMAR_MANIFESTO_APPROVED=1 --check failed: $out"
g checkout -q HEAD -- docs/bayan-grammar.md

# Audit gate refusal: when docs/audits and scripts/release/audit-gate.sh are present, cut.sh refuses both a missing
# minor audit report and an open HIGH finding without modifying VERSION or CHANGELOG.md, and passes once resolved.
cp "$root/scripts/release/audit-gate.sh" "$r/scripts/release/audit-gate.sh"
mkdir -p "$r/docs/audits/2027-01-01-1.2-audit"
out="$(bash "$cut" --check --grammar-manifesto-approved 1.2.3 2>&1)" && fail "--check passed with no audit report for 1.2"
grep -qF "no audit report found for 1.2" <<<"$out" || fail "no missing-audit-report message: $out"
printf '# Audit 1.2\n\nStatus: in progress\nRelease: 1.2.3\nSources: none recorded\n\n- [ ] **HIGH:** unfixed bug\n' \
  > "$r/docs/audits/2027-01-01-1.2-audit/summary.md"
out="$(bash "$cut" --grammar-manifesto-approved 1.2.3 2>&1)" && fail "cut accepted an open HIGH audit finding"
grep -qF "open HIGH audit findings block 1.2.3" <<<"$out" || fail "no open-HIGH audit message: $out"
cmp -s "$t/VERSION" "$r/VERSION" || fail "an audit-gate refusal changed VERSION"
cmp -s "$t/CHANGELOG" "$r/CHANGELOG.md" || fail "an audit-gate refusal changed CHANGELOG.md"
printf '# Audit 1.2\n\nStatus: done\nRelease: 1.2.3\nSources: none recorded\n\n- [x] **HIGH:** fixed bug\n' \
  > "$r/docs/audits/2027-01-01-1.2-audit/summary.md"
out="$(bash "$cut" --check --grammar-manifesto-approved 1.2.3 2>&1)" || fail "--check failed with clean 1.2 audit report: $out"
rm -rf "$r/docs/audits" "$r/scripts/release/audit-gate.sh"

[ -s "$r/changelog.d/summary.md" ] || fail "--check removed the summary"
cmp -s "$t/VERSION" "$r/VERSION" || fail "--check changed VERSION"
cmp -s "$t/CHANGELOG" "$r/CHANGELOG.md" || fail "--check changed CHANGELOG.md"

out="$(bash "$cut" --grammar-manifesto-approved 1.2.3)"
[ ! -e "$r/changelog.d/summary.md" ] || fail "cut left changelog.d/summary.md behind"
rm -r "$r/site"
for f in VERSION docs/bayan-spec.md CHANGELOG.md docs/specs/README.md; do
  grep -qx "changed $f" <<<"$out" || fail "no 'changed $f' in: $out"
done
[ "$(cat "$r/VERSION")" = 1.2.3 ] || fail "cut VERSION: $(cat "$r/VERSION")"
for d in bayan-spec bayan-grammar bayan-style DIAGNOSTICS STATUS; do
  grep -qx 'Version: 1.2.3 (matches `bayan --version`)' "$r/docs/$d.md" || fail "$d Version line"
  grep -qx 'Revisions applied: 0001–0003' "$r/docs/$d.md" || fail "$d Revisions line"
done
grep -qx 'Version: 1.2.3 (matches `bayan --version`)' "$r/docs/laws/README.md" || fail "release doc docs/laws/README.md Version line"
check cut
want="$(printf '%s\n' '# Changelog' '' '## [Unreleased]' '' "## [1.2.3] - $(date +%Y-%m-%d)" '' 'Mostly fixes.' '' '### Highlights' '- a new thing' '' \
  '### Before you upgrade' 'Nothing.' '' '### Known limits' '- none known' '' '### Added' '- a new thing' '' \
  '### Revisions' '- 0003 — Third (`docs/revisions/0003-third.md`)' '' '### Status changes' \
  '- `x` (Features): new, proposed' '- units (Features): spec-only → built' '' '## [1.2.2] - 2026-01-01' '' '- old')"
[ "$(cat "$r/CHANGELOG.md")" = "$want" ] || fail "CHANGELOG.md:
$(cat "$r/CHANGELOG.md")"
grep -qx -- '- units (Features): spec-only → built' <<<"$out" || fail "cut does not print the section: $out"
[ "$(bash "$r/scripts/release/package.sh" notes 1.2.3 | grep -c '^### ')" = 6 ] || fail "package.sh notes of the cut section"
[ "$(g rev-parse HEAD)" = "$head" ] || fail "cut committed"
[ "$(g tag --list | tr '\n' ' ')" = "v1.0.0 v1.2.2 " ] || fail "cut tagged: $(g tag --list)"

out="$(bash "$cut" 1.2.3 2>&1)" && fail "second cut accepted"
grep -q "already has a ## \[1.2.3\] section" <<<"$out" || fail "no repeat message: $out"
out="$(bash "$cut" 1.2 2>&1)" && fail "bad version accepted"
grep -q "'1.2' is not X.Y.Z" <<<"$out" || fail "no bad-version message: $out"
out="$(bash "$cut" 2.0.0 2>&1)" && fail "cut of another version accepted"
grep -q "VERSION is 1.2.3, not 2.0.0" <<<"$out" || fail "no version-mismatch message: $out"
out="$(bash "$nd" 1.2.4-dev 2>&1)" && fail "next-dev of a suffixed version accepted"

commit "release 1.2.3"
cp "$r/CHANGELOG.md" "$t/cl"
bash "$nd" 1.2.4 >/dev/null
[ "$(cat "$r/VERSION")" = 1.2.4-dev ] || fail "next-dev 1.2.4 VERSION: $(cat "$r/VERSION")"
cmp -s "$t/cl" "$r/CHANGELOG.md" || fail "next-dev changed CHANGELOG.md"
check "next-dev 1.2.4"

# No previous tag: every revision is listed and the status note says so. An enclosing repo holding a lower v* tag
# must not be consulted (git finds it once $r/.git is gone).
rm -rf "$r/.git"
(cd "$t" && git init -q -b outer \
  && git -c user.name=test -c user.email=test@example.invalid -c commit.gpgsign=false -c core.hooksPath=/dev/null commit -q --allow-empty -m outer \
  && git -c user.name=test -c user.email=test@example.invalid -c tag.gpgsign=false tag v1.0.0)
bash "$r/scripts/release/set-version.sh" 1.2.4-dev >/dev/null
printf '# The Bayān Manifesto\n\nVersion: 1.2.4-dev (matches `bayan --version`)\n\nEdition 1 · January 2027 · updated against the Bayān specification (revisions 0001–0003) and self-hosted compiler 1.2.4\n' > "$r/docs/manifesto/bayan-manifesto.md"
sed -i.bak 's/^## \[1.2.3\]/## [1.2.3x]/' "$r/CHANGELOG.md"
summary $'Nothing.\n'
out="$(bash "$cut" 1.2.4)"
grep -qx -- '- 0001 — First (`docs/revisions/0001-first.md`)' <<<"$out" || fail "untagged cut lacks 0001: $out"
grep -qx -- '- no previous v\* tag; nothing to compare' <<<"$out" || fail "untagged cut status note: $out"
echo PASS

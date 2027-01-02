#!/usr/bin/env bash
# Prepares release <X.Y.Z> in the working tree (docs/RELEASING.md); edits files only, never commits, tags or pushes.
#   cut.sh [--check] [--grammar-manifesto-approved] <X.Y.Z>
# --check runs only the refusals and edits nothing.
# --grammar-manifesto-approved (or BAYAN_GRAMMAR_MANIFESTO_APPROVED=1) acknowledges owner-approved edits to
# docs/bayan-grammar.md or docs/manifesto/bayan-manifesto.md since the previous tag.
# Sets VERSION, its mirrors and every release doc's `Version:` line to X.Y.Z (set-version.sh), each `Revisions applied:` line to the highest
# revision, regenerates docs/DIAGNOSTICS.md, docs/STATUS.md and docs/specs/README.md, and turns CHANGELOG.md's `## [Unreleased]` body into
# `## [X.Y.Z] - <today>` with two more lists: the revisions added since the previous v* tag (the highest v<A.B.C>
# below X.Y.Z, reachable from HEAD or not; git diff --diff-filter=A <tag> HEAD -- docs/revisions/) and the hand-kept docs/STATUS.md rows whose status cell changed since that tag.
# Refuses, before anything is changed, when a tracked file still contains the previous -dev version,
# except history (docs/bayan-progress-log.md, the answered questions, docs/plans, specs, revisions, handoffs, CHANGELOG.md, scripts/cleanup,
# work/) and bootstrap/bayan.c; and when docs/bayan-roadmap.md's `State of `dev` at <sha>, <YYYY-MM-DD>.` line is dated
# before the previous release tag (docs/RELEASING.md step 1); and when site/content/install.page does not name X.Y.Z as the current
# release or site/content/whats-new.page is not titled for X.Y.Z, or either is missing while site/content exists (the site
# deploys from main).
# Prints each file it changed and the new CHANGELOG section.
set -euo pipefail
# R13 (spec 020): a release never reuses a test result and records nothing; an inherited `on` is overridden.
export BAYAN_RESULT_CACHE=off

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
. "$root/scripts/release/version.sh"
die() { echo "cut: $*" >&2; exit 1; }

check_only=0
grammar_manifesto_approved="${BAYAN_GRAMMAR_MANIFESTO_APPROVED:-0}"
while [ $# -gt 0 ]; do
  case "$1" in
    --check) check_only=1; shift ;;
    --grammar-manifesto-approved) grammar_manifesto_approved=1; shift ;;
    *) break ;;
  esac
done
v="${1:?usage: cut.sh [--check] [--grammar-manifesto-approved] <X.Y.Z>}"
grep -Eqx '[0-9]+\.[0-9]+\.[0-9]+' <<<"$v" || die "'$v' is not X.Y.Z"
cur="$(bayan_version "$root")"
case "$cur" in "$v"|"$v"-*) ;; *) die "VERSION is $cur, not $v or $v-…; set it with next-dev.sh or set-version.sh first" ;; esac
cl="$root/CHANGELOG.md"
grep -qx '## \[Unreleased\]' "$cl" || die "CHANGELOG.md has no '## [Unreleased]' line"
! grep -q "^## \[$v\]" "$cl" || die "CHANGELOG.md already has a ## [$v] section"
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT

# Git is used only when $root is itself a work tree's top level, never an enclosing repo.
top="$(git -C "$root" rev-parse --show-toplevel 2>/dev/null || true)"
prev=""
if [ "$top" = "$(cd -P "$root" && pwd -P)" ]; then
  # Release tags sit on main's merge commits, which dev does not descend from: pick by version, not ancestry.
  prev="$(git -C "$root" tag --list 'v[0-9]*.[0-9]*.[0-9]*' --sort=-v:refname | grep -Ex 'v[0-9]+\.[0-9]+\.[0-9]+' \
    | awk -F'[v.]' -v c="$v" 'BEGIN { split(c, w, ".") }
        { for (i = 1; i <= 3; i++) { if ($(i + 1) + 0 < w[i] + 0) { print; exit } if ($(i + 1) + 0 > w[i] + 0) next } }' \
    | sed -n 1p || true)"
fi

# The roadmap is kept live (docs/RELEASING.md step 1): its dated line must not predate the previous release. ISO dates
# sort lexically, so they are compared as strings.
if [ -n "$prev" ] && [ "$top" = "$(cd -P "$root" && pwd -P)" ] && [ -f "$root/docs/bayan-roadmap.md" ]; then
  rdate="$(head -n 10 "$root/docs/bayan-roadmap.md" \
    | sed -n 's/^State of `dev` at [^,]*, \([0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]\)\..*$/\1/p' | sed -n 1p || true)"
  [ -n "$rdate" ] || die "docs/bayan-roadmap.md has no 'State of \`dev\` at <sha>, <YYYY-MM-DD>.' line in its first 10 lines; update the roadmap (docs/RELEASING.md step 1)"
  prevdate="$(git -C "$root" log -1 --format=%cs "$prev" 2>/dev/null || true)"
  if [ -n "$prevdate" ] && [[ "$rdate" < "$prevdate" ]]; then
    die "docs/bayan-roadmap.md is dated $rdate, before $prev ($prevdate); update the roadmap (docs/RELEASING.md step 1)"
  fi
fi

# The site deploys from main on every push (.github/workflows/pages.yml), so the release commit must carry its pages for X.Y.Z
# (docs/RELEASING.md step 1): Pages showed 0.4.1 after the 0.4.3 tag because the release commit did not.
site="$root/site/content"
# A moved or renamed page must not turn its check off: with site/content present, all three pages must be there.
if [ -d "$site" ]; then
  for page in install.page whats-new.page ref-cli.page; do
    [ -f "$site/$page" ] || die "site/content/$page is missing; update the site pages (docs/RELEASING.md step 1)"
  done
fi
if [ -f "$site/install.page" ] && ! grep -qF "The current release is Bayan $v," "$site/install.page"; then
  die "site/content/install.page does not say 'The current release is Bayan $v,'; update the site pages (docs/RELEASING.md step 1)"
fi
# The derived samples must name X.Y.Z too: install.page's archive names and --version line, ref-cli.page's doctor line.
# Each must be present (a reworded sample must not turn its check off) and none may name another version.
sample_check() {  # <file> <grep -E pattern: its x.y.z matches> <what>
  [ -f "$1" ] || return 0
  local found; found="$(grep -oE "$2" "$1" | grep -oE '[0-9]+\.[0-9]+\.[0-9]+' | sort -u || true)"
  [ -n "$found" ] || die "${1#"$root"/} has no $3; update the site pages (docs/RELEASING.md step 1)"
  [ "$found" = "$v" ] || die "${1#"$root"/} $3 names $(tr '\n' ' ' <<<"$found")instead of $v; update the site pages (docs/RELEASING.md step 1)"
}
sample_check "$site/install.page" 'bayan-[0-9]+\.[0-9]+\.[0-9]+-(macos|linux|windows)-' "archive names (bayan-$v-<target>)"
sample_check "$site/install.page" 'prints <code>bayan [0-9]+\.[0-9]+\.[0-9]+' "--version sample (prints bayan $v)"
sample_check "$site/ref-cli.page" '◆ bayan +[0-9]+\.[0-9]+\.[0-9]+' "doctor sample (◆ bayan $v)"
if [ -f "$site/whats-new.page" ] && ! grep -qxF "title: What's new in $v" <<<"$(sed -n 1p "$site/whats-new.page")"; then
  die "site/content/whats-new.page is not titled 'What's new in $v'; update the site pages (docs/RELEASING.md step 1)"
fi

# Nothing but VERSION and the files set-version.sh rewrites may still say the previous -dev version. Checked before the
# bump, so a refusal changes nothing and a rerun checks again.
if [ "$cur" != "$v" ] && [ "$top" = "$(cd -P "$root" && pwd -P)" ]; then
  mine=(":!VERSION")
  for f in $(bayan_mirrors | cut -f1) $bayan_release_docs; do mine+=(":!$f"); done
  # History keeps old versions (dated research snapshots and script-test fixtures too); bootstrap/bayan.c is regenerated by land.sh after the cut (docs/RELEASING.md step 2).
  left="$(git -C "$root" grep -IlF -- "$cur" -- . ':!docs/bayan-progress-log.md' ':!docs/decisions/*-answered-questions.md' ':!docs/plans/**' ':!docs/specs/**' \
    ':!docs/revisions/**' ':!docs/handoffs/**' ':!CHANGELOG.md' ':!docs/research/**' ':!scripts/**/*.test.sh' ':!scripts/cleanup/**' ':!work/**' ':!bootstrap/bayan.c' "${mine[@]}" || true)"
  # In those files only the lines set-version.sh rewrites may hold it: check each as set-version.sh will leave it.
  still() { grep -qF -- "$cur" <<<"$(sed -E "$2" "$root/$1")" && left+="${left:+$'\n'}$1"; true; }
  while IFS=$'\t' read -r file pre suf; do
    [ ! -f "$root/$file" ] || still "$file" "s#$pre[^\"/ ]+$suf#\\1$v\\2#"
  done < <(bayan_mirrors)
  for doc in $bayan_release_docs; do
    [ ! -f "$root/$doc" ] || still "$doc" "1,10s/^Version: [^ ]+ \\(matches/Version: $v (matches/"
  done
  [ -z "$left" ] || die "tracked files still contain $cur (nothing was changed):
$left"
fi
# The release notes open with a summary (docs/RELEASING.md step 1); 0.5.8 was published without one.
sum="$root/changelog.d/summary.md"
[ -s "$sum" ] || die "changelog.d/summary.md is missing: write the summary the release notes open with (docs/RELEASING.md step 1)"
for h in Highlights 'Before you upgrade' 'Known limits'; do
  awk -v h="### $h" '$0 == h { on = 1; next } /^### / { on = 0 } on && NF { ok = 1 } END { exit !ok }' "$sum" \
    || die "changelog.d/summary.md has no '### $h' section with text (docs/RELEASING.md step 1)"
done
# Grammar & manifesto gate: the manifesto's compiler version must match X.Y.Z, and any non-mechanical edits to
# docs/bayan-grammar.md or docs/manifesto/bayan-manifesto.md (committed since $prev or uncommitted) require explicit
# owner approval via --grammar-manifesto-approved or BAYAN_GRAMMAR_MANIFESTO_APPROVED=1.
manifesto="$root/docs/manifesto/bayan-manifesto.md"
if [ -f "$manifesto" ]; then
  mver="$(head -n 15 "$manifesto" \
    | sed -En 's/.*updated against.*self-hosted compiler ([0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.]+)?).*/\1/p' | sed -n 1p || true)"
  [ -n "$mver" ] || die "docs/manifesto/bayan-manifesto.md has no 'updated against ... self-hosted compiler <X.Y.Z>' line in its first 15 lines; verify and update the manifesto with owner approval"
  [ "$mver" = "$v" ] || die "docs/manifesto/bayan-manifesto.md names self-hosted compiler $mver, not $v; verify and update the manifesto with owner approval"
fi
if [ "$grammar_manifesto_approved" != 1 ] && [ "$top" = "$(cd -P "$root" && pwd -P)" ]; then
  gm_base="${prev:-HEAD}"
  gm_edited=""
  for doc in docs/bayan-grammar.md docs/manifesto/bayan-manifesto.md; do
    [ -e "$root/$doc" ] || git -C "$root" cat-file -e "$gm_base:$doc" 2>/dev/null || continue
    if [ -n "$(git -C "$root" diff -U0 "$gm_base" -- "$doc" \
      | grep -E '^[+-]' \
      | grep -Ev '^(\+\+\+|---) ' \
      | grep -Ev '^[+-](Version: [^ ]+ \(matches `bayan --version`\)|Revisions applied: 0001–[0-9]+)$' || true)" ]; then
      gm_edited+="${gm_edited:+, }$doc"
    fi
  done
  [ -z "$gm_edited" ] || die "$gm_edited changed since $gm_base; owner approval is required (re-run with --grammar-manifesto-approved or BAYAN_GRAMMAR_MANIFESTO_APPROVED=1)"
fi
if [ -d "$root/docs/audits" ] && [ -f "$root/scripts/release/audit-gate.sh" ]; then
  bash "$root/scripts/release/audit-gate.sh" "$v" --root "$root" >/dev/null \
    || die "open HIGH audit findings block $v (run bash scripts/release/audit-gate.sh $v)"
fi
if [ "$check_only" = 1 ]; then
  exit 0
fi
bash "$root/scripts/release/set-version.sh" "$v"
rev="$(bayan_latest_revision "$root")"
for doc in $bayan_header_docs; do
  sed -E "1,10s/^Revisions applied: 0001–[0-9]+\$/Revisions applied: 0001–$rev/" "$root/$doc" > "$t/doc"
  if ! cmp -s "$t/doc" "$root/$doc"; then cat "$t/doc" > "$root/$doc"; echo "changed $doc"; fi
done
for g in diagnostics:docs/DIAGNOSTICS.md status:docs/STATUS.md spec-index:docs/specs/README.md; do
  doc="${g#*:}"; cp "$root/$doc" "$t/before"
  bash "$root/scripts/docs/gen-${g%%:*}.sh" --write
  cmp -s "$t/before" "$root/$doc" || echo "changed $doc"
done

# The revisions added since $prev (all of them with no previous tag), as `- <title> (`path`)`.
if [ -n "$prev" ]; then git -C "$root" diff --name-only --diff-filter=A "$prev" HEAD -- docs/revisions/
else (cd "$root" && ls docs/revisions/*.md); fi | grep -E '^docs/revisions/[0-9]{4}-[^/]*\.md$' | LC_ALL=C sort > "$t/revs" || true
: > "$t/revlist"
while read -r f; do
  title="$(grep -m 1 '^# ' "$root/$f" | sed 's/^# //' || true)"
  printf -- '- %s (`%s`)\n' "${title:-${f##*/}}" "$f" >> "$t/revlist"
done < "$t/revs"
[ -s "$t/revlist" ] || echo "- none" > "$t/revlist"

# rows <STATUS.md>: section TAB name TAB status for each row of a hand-kept table (sections not marked generated).
rows() {
  LC_ALL=C awk -F'|' '
    /^## / { sec = substr($0, 4); gen = sec ~ /\(generated\)$/; next }
    { gsub(/\\\|/, "\001"); $0 = $0 }
    gen || !/^\| / || /^\|---/ || NF < 5 { next }
    { name = $2; st = $4; gsub(/^ +| +$/, "", name); gsub(/^ +| +$/, "", st)
      if (name == "name" && st == "status") next
      gsub(/\001/, "\\|", name); print sec "\t" name "\t" st }' "$1" | LC_ALL=C sort -t "$(printf '\t')" -k1,2
}
rows "$root/docs/STATUS.md" > "$t/new"
if [ -z "$prev" ]; then echo "- no previous v* tag; nothing to compare" > "$t/stlist"
elif ! git -C "$root" show "$prev:docs/STATUS.md" > "$t/old-status" 2>/dev/null; then
  echo "- docs/STATUS.md is new since $prev; every row is new" > "$t/stlist"
else
  rows "$t/old-status" > "$t/old"
  LC_ALL=C awk -F'\t' 'NR == FNR { old[$1 "\t" $2] = $3; next }
    !(($1 "\t" $2) in old) { printf "- %s (%s): new, %s\n", $2, $1, $3; next }
    old[$1 "\t" $2] != $3 { printf "- %s (%s): %s → %s\n", $2, $1, old[$1 "\t" $2], $3 }' "$t/old" "$t/new" > "$t/stlist"
  [ -s "$t/stlist" ] || echo "- none" > "$t/stlist"
fi

# Fold the changelog.d and docs/progress-log.d fragments into Unreleased before it is cut (a --check run only validates them).
frag="$(dirname "${BASH_SOURCE[0]}")/../docs/assemble-fragments.sh"
if [ -f "$frag" ]; then
  if [ "$check_only" = 1 ]; then BAYAN_FRAGMENTS_ROOT="$root" bash "$frag" --check || die "fragment syntax errors"
  else BAYAN_FRAGMENTS_ROOT="$root" bash "$frag" --write || die "could not fold the fragments"; fi
fi

# The new section: the Unreleased body (blank edges trimmed), then the two lists; Unreleased is left empty.
awk '/^## \[Unreleased\]$/ { on = 1; next } on && /^## \[/ { exit } on' "$cl" \
  | awk 'NF { last = NR } { l[NR] = $0 } END { for (i = 1; i <= last; i++) if (s || l[i] != "") { s = 1; print l[i] } }' > "$t/body"
{ printf '## [%s] - %s\n\n' "$v" "$(date +%Y-%m-%d)"
  cat "$sum"; echo
  if [ -s "$t/body" ]; then cat "$t/body"; echo; fi
  printf '### Revisions\n'; cat "$t/revlist"
  printf '\n### Status changes\n'; cat "$t/stlist"; } > "$t/section"
awk -v sec="$t/section" '
  /^## \[Unreleased\]$/ { print; print ""; while ((getline l < sec) > 0) print l; print ""; skip = 1; next }
  skip && /^## \[/ { skip = 0 }
  !skip' "$cl" > "$t/cl"
cat "$t/cl" > "$cl"
rm -f "$sum"
echo "changed CHANGELOG.md"
cat "$t/section"

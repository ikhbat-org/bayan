#!/usr/bin/env bash
# The versioned-docs gate, run by .github/workflows/ci.yml (docs/RELEASING.md). Prints one line per failure and exits
# 1 on any:
#   (a) the `Version:` line of each release doc (version.sh `bayan_release_docs`) is `Version: <VERSION> (matches …)`;
#   (b) docs/revisions/NNNN-*.md runs 0001..highest with no gap or repeat, and each header doc's
#       `Revisions applied:` line is `0001–<highest>`;
#   (c) docs/DIAGNOSTICS.md, docs/STATUS.md and docs/specs/README.md equal what scripts/docs/gen-diagnostics.sh,
#       gen-status.sh and gen-spec-index.sh print;
#   (d) every code and test mirror of VERSION (version.sh `bayan_mirrors`) holds VERSION;
#   (e) every `(not in A.B` / `(partial in A.B` status tag in the spec, grammar and style names the major.minor of
#       VERSION, `-dev` stripped (revision 0020);
#   (f) every BYNnnnn cited in the spec, grammar and style has a row in docs/DIAGNOSTICS.md (a descriptor, a code comment
#       or a docs/diagnostics-allocated.txt line; revision 0023);
#   (g) every `SPEC §N` / `spec §N.M` cited in docs/ and in code comments under csharp/, src/ and lib/ names a numbered
#       heading of docs/bayan-spec.md. Not checked: historical text that cites the spec as it was (docs/revisions, plans,
#       specs, handoffs, export, bayan-progress-log.md, the answered questions (docs/decisions/*-answered-questions.md),
#       CHANGELOG, suq-round3-review-response.md, and bayan-concurrency.md, which cites the removed §13.1–13.5 on purpose),
#       and a bare `§N` (it may cite the grammar or another doc);
#   (h) every record doc (specs, plans, decisions, revisions, audits, the progress log, the proposals and the laws
#       design) has `Status:`, `Release:` and `Sources:` lines in its first ten lines (docs/laws: the `status:`,
#       `release:` and `sources:` frontmatter keys, also in the first ten lines), and its release is a `## [X.Y.Z]` version in CHANGELOG.md, the
#       VERSION target (`-dev` stripped) or `unscheduled`; every snapshot doc (export, misc, the design rounds, the Sūq
#       reports and the other dated notes) has a `Snapshot:` line in its first ten lines. Release docs are neither;
#   (i) every docs/revisions/NNNN-*.md is cited in docs/bayan-feature-history.md and every numbered section of the spec
#       has a row there (scripts/docs/check-history.sh prints one line per problem);
#   (j) the writing rules scripts/docs/prose-check.sh checks. Warn-only (plan 022): prints the count and does not fail
#       until the brevity pass is done;
#   (m) no merge-conflict marker (<<<<<<<, |||||||, >>>>>>> at a line start) in a tracked .md file or CHANGELOG.md;
#   (l) the fragments in changelog.d/ and docs/progress-log.d/ pass scripts/docs/assemble-fragments.sh --check;
#   (k) no table row of the spec, grammar and style writes a name-first local (`let x: T`, `for x: T`) in its second
#       cell, the Canonical (or After) column (revision 0035).
#   (n) README.md's std table (the `| Piece | What it gives you |` table) names, in backticks, every module under lib/std
#       (`std.a.b` for lib/std/a/b/*.byn), every built-in namespace src/semantics/builtins.byn declares (`at: "X.y"`,
#       `Rt` excepted) and each name in readme_std_types. Skipped when lib/std does not exist.
set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
root="${BAYAN_DOCS_ROOT:-$here}"
. "$here/scripts/release/version.sh"
failed=0
fail() { echo "check: $*"; failed=1; }

v="$(bayan_version "$root" 2>&1)" || { echo "check: $v"; exit 1; }
rev="$(bayan_latest_revision "$root")"

# (b) the revision sequence
if [ -z "$rev" ]; then fail "no docs/revisions/NNNN-*.md"; else
  for ((n = 1; n <= 10#$rev; n++)); do
    nnnn="$(printf '%04d' "$n")"; set -- "$root"/docs/revisions/"$nnnn"-*.md
    if [ ! -e "$1" ]; then fail "docs/revisions/$nnnn-*.md is missing (revisions run 0001–$rev)"
    elif [ $# -gt 1 ]; then fail "docs/revisions has $# files numbered $nnnn"; fi
  done
fi

# (a) the Version line, in the first ten lines of each release doc
for doc in $bayan_release_docs; do
  [ -f "$root/$doc" ] || { fail "$doc not found"; continue; }
  line="$(head -n 10 "$root/$doc" | grep -m 1 '^Version: ' || true)"
  want="Version: $v (matches \`bayan --version\`)"
  [ "$line" = "$want" ] || fail "$doc: '${line:-no Version: line}' is not '$want'"
done

# (b) the Revisions applied line, in the first ten lines of each header doc
for doc in $bayan_header_docs; do
  [ -f "$root/$doc" ] || continue
  line="$(head -n 10 "$root/$doc" | grep -m 1 '^Revisions applied: ' || true)"
  [ -z "$rev" ] || [ "$line" = "Revisions applied: 0001–$rev" ] \
    || fail "$doc: '${line:-no Revisions applied: line}' is not 'Revisions applied: 0001–$rev'"
done

# (c) the generated files
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
for g in diagnostics:docs/DIAGNOSTICS.md status:docs/STATUS.md spec-index:docs/specs/README.md; do
  gen="scripts/docs/gen-${g%%:*}.sh"; doc="${g#*:}"
  if ! BAYAN_DOCS_ROOT="$root" bash "$here/$gen" > "$t/out" 2> "$t/err"; then fail "$gen failed: $(head -n 1 "$t/err")"
  elif [ ! -f "$root/$doc" ]; then fail "$doc not found; run bash $gen --write"
  elif ! cmp -s "$t/out" "$root/$doc"; then fail "$doc is stale; run bash $gen --write"; fi
done

# (d) the mirrors
while IFS=$'\t' read -r file pre suf; do
  [ -f "$root/$file" ] || { fail "$file not found"; continue; }
  found="$(sed -nE "s#.*$pre([^\"/ ]+)$suf.*#\\2#p" "$root/$file")"
  [ -n "$found" ] || { fail "$file: no version found"; continue; }
  for got in $found; do
    [ "$got" = "$v" ] || fail "$file says $got, VERSION says $v; run bash scripts/release/set-version.sh $v"
  done
done < <(bayan_mirrors)

# (e) status tags
mm="$(cut -d. -f1-2 <<< "${v%%-*}")"
for doc in docs/bayan-spec.md docs/bayan-grammar.md docs/bayan-style.md; do
  [ -f "$root/$doc" ] || continue
  while IFS=: read -r line tag; do
    [ "${tag##* in }" = "$mm" ] || fail "$doc:$line has the status tag '$tag', which is not for $mm (VERSION $v)"
  done < <(grep -noE '\((not|partial) in [0-9]+\.[0-9]+' "$root/$doc")
done

# (f) cited codes
if [ -f "$root/docs/DIAGNOSTICS.md" ]; then
  for doc in docs/bayan-spec.md docs/bayan-grammar.md docs/bayan-style.md; do
    [ -f "$root/$doc" ] || continue
    for code in $(grep -oE 'BYN[0-9]{4}' "$root/$doc" | sort -u); do
      grep -qE "^\| (\[$code\]\(|$code \|)" "$root/docs/DIAGNOSTICS.md" \
        || fail "$doc cites $code, which has no row in docs/DIAGNOSTICS.md; add it to docs/diagnostics-allocated.txt"
    done
  done
fi

# (k) canonical cells: the second cell of a table row in the spec, grammar and style writes no name-first local
for doc in docs/bayan-spec.md docs/bayan-grammar.md docs/bayan-style.md; do
  [ -f "$root/$doc" ] || continue
  while IFS= read -r line; do fail "$doc:$line"; done < <(sed 's/\\|/¦/g' "$root/$doc" | awk -F'|' '/^\|/ && $3 ~ /`(let|var|const|for) [a-z][A-Za-z0-9_]*: / {
    print NR " writes a name-first local in its second (canonical) cell; locals are type first (revision 0035)" }')
done

# (g) cited spec sections
if [ -f "$root/docs/bayan-spec.md" ]; then
  heads="$(sed -nE 's/^#{2,3} ([0-9]+(\.[0-9]+)?)\.? .*/\1/p' "$root/docs/bayan-spec.md")"
  while IFS=: read -r file line text; do
    for c in $(grep -oiE "spec('s)? §[0-9]+(\.[0-9]+)?" <<< "$text" | grep -oE '[0-9]+(\.[0-9]+)?$'); do
      grep -qxF "$c" <<< "$heads" || fail "${file#"$root"/}:$line cites spec §$c, which is not a heading of docs/bayan-spec.md"
    done
  done < <(cd "$root" && grep -rnIiE "spec('s)? §[0-9]+" $(for d in docs csharp src lib; do [ -d "$d" ] && echo "$d"; done) \
    --exclude-dir=revisions --exclude-dir=plans --exclude-dir=specs --exclude-dir=handoffs --exclude-dir=export \
    --exclude-dir=bin --exclude-dir=obj --exclude=bayan-progress-log.md --exclude='*-answered-questions.md' --exclude='CHANGELOG*' --exclude=bayan-concurrency.md \
    --exclude=suq-round3-review-response.md --exclude=bayan-spec.md | sed "s#^#$root/#")
fi

# (h) record and snapshot headers
released="$(sed -nE 's/^## \[([0-9]+\.[0-9]+\.[0-9]+)\].*/\1/p' "$root/CHANGELOG.md" 2>/dev/null)"
while IFS= read -r doc; do
  case " $(echo $bayan_release_docs) " in *" $doc "*) continue ;; esac
  case "$doc" in
    docs/specs/*|docs/plans/*|docs/decisions/*|docs/revisions/*|docs/audits/*|docs/laws/*|docs/handoffs/*|docs/bayan-progress-log.md \
    |docs/bayan-style-proposal.md|docs/bayan-shorthands-proposal.md|docs/design/laws-contracts-and-parallel-iterators.md|docs/float.md|docs/bayan-build-process.md|docs/bayan-architecture.md|docs/bayan-guarantees.md)
      top="$(head -n 10 "$root/$doc")"
      [ "$(head -n 1 "$root/$doc")" != "---" ] \
        || top="$(sed -E 's/^status: /Status: /; s/^release: /Release: /; s/^sources: /Sources: /' <<< "$top")"
      for key in Status Release Sources; do
        grep -q "^$key: " <<< "$top" || fail "$doc: no $key: line in the first ten lines (record doc)"
      done
      rel="$(grep -m 1 '^Release: ' <<< "$top" | sed -E 's/^Release: ([^ ;,(]+).*/\1/')"
      [ -z "$rel" ] || [ "$rel" = unscheduled ] || [ "$rel" = "${v%%-*}" ] \
        || grep -qxF "$rel" <<< "$released" \
        || fail "$doc: Release: $rel is not a released version (CHANGELOG.md), ${v%%-*} or unscheduled" ;;
    docs/export/*|docs/misc/*|docs/bayan-design-round-*|docs/suq-*|docs/bayan-reference-app-*|docs/bayan-status-for-suq.md \
    |docs/bayan-brand-brief.md|docs/bayan-additional-concepts.md|docs/bayan-going-public.md|docs/laws-and-decisions.md|docs/design/lessons-from-other-languages.md|docs/design/2026-12-04-approved-changes.md|docs/design/2026-12-04-diagnostic-code-taxonomy.md \
    |docs/bayan-dev-process.md|docs/design/2026-12-05-dev-process-review.md|docs/design/2026-12-08-editor-in-bayan-evaluation.md \
    |docs/design/2026-12-09-kit-ui-decisions-so-far.md|docs/design/2026-12-09-kit-ui-what-it-takes.md \
    |docs/design/2026-12-10-local-path-dependencies.md|docs/design/2026-12-10-stored-callbacks-options.md \
    |docs/design/2026-12-10-swift-cross-ui-lessons.md|docs/design/2026-12-10-closures-on-owned-dyn.md \
    |docs/design/2026-12-11-ffi-state-and-pointers.md|docs/design/2026-12-11-objc-instance-state.md \
    |docs/design/2026-12-13-safe-c-study.md|docs/design/2026-12-17-std-file-handle.md \
    |docs/design/2026-12-17-std-dir-entries.md|docs/design/2026-12-19-plain-function-params-escape.md \
    |docs/design/2026-12-19-process-cleanup-and-signals.md|docs/design/2026-12-19-per-module-c-cache.md \
    |docs/design/2026-12-19-fiber-test-runner.md|docs/design/2026-12-19-test-time-budget.md|docs/design/2026-12-19-faster-landings.md|docs/design/2026-12-19-golden-result-cache.md|docs/design/2026-12-19-golden-compile-once.md|docs/design/2026-12-19-particles-with-into.md|docs/design/2026-12-22-text-memory-before-after.md|docs/design/2026-12-24-std-file-system.md|docs/design/2026-12-24-moving-between-tasks.md|docs/design/2026-12-24-open-questions-brief.md|docs/design/2026-12-25-language-changes.md|docs/bayan-lambdas-and-closures.md|docs/research/*)
      grep -q '^Snapshot: ' <<<"$(head -n 10 "$root/$doc")" || fail "$doc: no Snapshot: line in the first ten lines (snapshot doc)" ;;
    docs/progress-log.d/*) ;;   # fragments folded into the progress log at release (scripts/docs/assemble-fragments.sh)
    docs/lessons/*) ;;   # traps for agents, capped and re-checked each release by its own rules; no header
    docs/assets/*) ;;   # brand kit and images: assets, not docs
    docs/design/assets/*) ;;   # raw inputs (research reports) cited by a design snapshot
    docs/diagnostics/*) ;;   # embedded in `bayan explain` and bootstrap/bayan.c; no header until decided (plan 016)
    docs/roadmap/*) ;;   # per-minor-release roadmap breakdowns linked from docs/bayan-roadmap.md
    docs/manifesto/axiom-to-test.md) ;;   # manifesto axiom-to-test index, checked by manifesto-examples.sh
    *) fail "$doc is not a release, record or snapshot doc; add it to bayan_release_docs (scripts/release/version.sh) or to a kind in check.sh (h)" ;;
  esac
done < <(cd "$root" && find docs -name '*.md' -type f | LC_ALL=C sort)

# fragment syntax (changelog.d, docs/progress-log.d)
if [ -f "$here/scripts/docs/assemble-fragments.sh" ]; then
  out="$(BAYAN_FRAGMENTS_ROOT="$root" bash "$here/scripts/docs/assemble-fragments.sh" --check 2>&1)" || fail "$out"
fi

# (i) the feature history
while IFS= read -r line; do fail "$line"; done < <(BAYAN_DOCS_ROOT="$root" bash "$here/scripts/docs/check-history.sh" 2>&1 || true)

# (o) roadmap dependencies and series-file parity
if [ -f "$root/docs/bayan-roadmap.md" ] && [ -f "$here/scripts/docs/roadmap-check.sh" ]; then
  out="$(BAYAN_DOCS_ROOT="$root" bash "$here/scripts/docs/roadmap-check.sh" 2>&1)" || fail "$out"
fi

# (p) manifesto axiom-to-test paths and fenced examples
if [ -f "$root/docs/manifesto/bayan-manifesto.md" ] && [ -f "$root/docs/manifesto/axiom-to-test.md" ] \
  && [ -f "$here/scripts/docs/manifesto-examples.sh" ]; then
  out="$(BAYAN_DOCS_ROOT="$root" bash "$here/scripts/docs/manifesto-examples.sh" 2>&1)" || fail "$out"
fi

# (q) spec-tag probes and generated STATUS blocks
if [ -f "$root/docs/bayan-spec.md" ] && [ -f "$root/docs/STATUS.md" ] \
  && [ -f "$here/scripts/docs/spec-tag-probes.sh" ]; then
  out="$(BAYAN_DOCS_ROOT="$root" bash "$here/scripts/docs/spec-tag-probes.sh" 2>&1)" || fail "$out"
fi

# (j) the writing rules, warn-only
if [ -f "$here/scripts/docs/prose-check.sh" ]; then
  n="$(BAYAN_DOCS_ROOT="$root" bash "$here/scripts/docs/prose-check.sh" 2>&1 | grep -c '^prose: ' || true)"
  [ "$n" = 0 ] || echo "warn: $n prose findings (bash scripts/docs/prose-check.sh lists them; not failing yet, plan 022)"
fi

# (n) README's std table names every std module and built-in namespace, so a new one cannot go unmentioned
readme_std_types="List Map StrBuf Arena File DirEntry Callbacks Utf8"
if [ -d "$root/lib/std" ]; then
  std_table="$(awk '/^\| Piece \| What it gives you \|/ { on = 1; next } on && /^\|/ { print; next } on { exit }' "$root/README.md" 2>/dev/null)"
  if [ -z "$std_table" ]; then
    fail "README.md: no std table (a '| Piece | What it gives you |' header) to check against lib/std (n)"
  else
    std_names="$(cd "$root/lib/std" && find . -name '*.byn' ! -name '*.test.byn' -type f \
      | sed -E 's|^\./||; s|/[^/]*$||' | grep -v '\.byn$' | LC_ALL=C sort -u | sed 's|/|.|g; s|^|std.|')"
    std_builtins="$(grep -o 'at: "[A-Z][A-Za-z0-9]*\.' "$root/src/semantics/builtins.byn" 2>/dev/null \
      | sed -E 's/^at: "//; s/\.$//' | grep -vx Rt | LC_ALL=C sort -u)"
    for n in $(printf '%s\n' $std_names $std_builtins $readme_std_types | LC_ALL=C sort -u); do
      grep -qF "\`$n\`" <<< "$std_table" \
        || fail "README.md: the std table ('| Piece | What it gives you |') does not name \`$n\`; add a row or mention it in one"
    done
  fi
fi

# (m) leftover conflict markers, including zdiff3 base sections that naive resolution leaves behind
while IFS= read -r hit; do fail "$hit: a merge-conflict marker is left in the file"; done \
  < <(git -C "$root" grep -nE '^(<{7} |\|{7} |>{7} )' -- '*.md' 2>/dev/null | cut -d: -f1,2)

exit "$failed"

#!/usr/bin/env bash
# The contract-diff gate (0.5.6, decision docs/decisions/2026-12-14-022-contract-gate-approval.md): refuses a branch that
# removes or weakens an `expects`, a `requires` or a law's `## Statement`, unless the owner approved that change on <base>.
#   scripts/ci/contract-diff-check.sh <base> <head> [<branch>...]
# Compares the merge base of <base> and <head> with <head>, for each changed `.byn` outside tests/ and each changed
# docs/laws/NNN-*.md. A `.byn` is read through `bayan dump-contracts` (one line per contract: symbol, kind, its top-level
# `&&` terms), compared per (symbol, kind) as term sets (every clause of that symbol and kind together):
#   added     only at head                                      pass
#   narrowed  head's terms a strict superset of the base's      pass
#             (a new top-level `||` term included)
#   removed   only at the base (a rename is removed + added)    refused
#   loosened  head's terms a strict subset, or a base term is
#             gone and a new term of head is a top-level `||`   refused
#   changed   any other difference                              refused
#   unparsed  dump-contracts fails on either side               refused (symbol `<file>`)
# A law (symbol: its NNN): a new file passes; a deleted file or a removed `## Statement` is removed; any change to the
# Statement's text (to the next `## ` or the end, whitespace runs collapsed) is changed.
# A refused change passes when `approved` finds the owner's row for it (below). One line per change on stdout:
#   <verdict> <path> <symbol> <kind>: <old> -> <new>     (terms joined by ` && `, `-` for none)
# followed by `(approved)` on a refused change that has an approval row.
# <branch>: the names an approval row may give; default: every local branch pointing at <head>, and every
# remote-tracking one with its remote stripped (refs/remotes/origin/x gives x), so a merged remote ref or sha finds them.
# When <head> is the commit `dev` or `origin/dev` names and <base> the one `main` names (dev into main), the rows of <head>'s approvals
# file count too, whatever branch they name: they were approved on dev for the branches dev merged.
# The `bayan`: $CONTRACT_DIFF_BAYAN, else <base>'s pinned bayan (../pinned-bayan.sh beside this script, PINNED_BAYAN_REF
# the newest commit at or before <base> touching bootstrap/ on its first-parent line, so a new dev tip reuses the cached build), so a branch
# cannot change the dumper that judges it; it is built only when a changed `.byn` existed at the merge base. When that
# bayan has no dump-contracts (a <base> from before this gate: `help dump-contracts` prints the driver's unknown-command
# line), the `.byn` files are skipped with `contract-diff-check: skipped, <base> has no dump-contracts` on stderr; laws are
# still checked. Any other failure of that bayan exits 2.
# A diff that changes docs/decisions/contract-approvals.tsv is refused (`changed docs/decisions/contract-approvals.tsv
# <file> approvals: - -> -`, never approvable) unless it is dev into main: the owner commits rows on dev directly.
# pre-merge.sh runs this script and pinned-bayan.sh as <base> has them, so a branch cannot replace either.
# Exit 0 pass, 1 refused, 2 usage or git error. bash 3.2.
set -uo pipefail
[ $# -ge 2 ] || { echo "usage: scripts/ci/contract-diff-check.sh <base> <head> [<branch>...]" >&2; exit 2; }
base_ref="$1"; head_ref="$2"; shift 2
here="$(cd "$(dirname "$0")" && pwd)" || exit 2  # pinned-bayan.sh is read from ../ (pre-merge runs <base>'s copies from tmp/)
top="$(git rev-parse --show-toplevel 2> /dev/null)" || { echo "contract-diff-check: not in a git repo" >&2; exit 2; }
cd "$top" || exit 2
base="$(git rev-parse -q --verify "$base_ref^{commit}")" || { echo "contract-diff-check: no commit $base_ref" >&2; exit 2; }
head="$(git rev-parse -q --verify "$head_ref^{commit}")" || { echo "contract-diff-check: no commit $head_ref" >&2; exit 2; }
mb="$(git merge-base "$base" "$head")" || mb="$base"
branches="$*"
[ -n "$branches" ] || branches="$( { git for-each-ref --points-at "$head" --format='%(refname:short)' refs/heads
  git for-each-ref --points-at "$head" --format='%(refname:lstrip=3)' refs/remotes | grep -vx 'HEAD'; } | LC_ALL=C sort -u | tr '\n' ' ')"
work="$top/tmp/contract-diff/$$"
rm -rf "$work"; mkdir -p "$work" || exit 2
trap 'rm -rf "$work"' EXIT
git show "$base:docs/decisions/contract-approvals.tsv" > "$work/approvals.tsv" 2> /dev/null || : > "$work/approvals.tsv"
# dev into main: the rows were approved on dev for the feature branches dev merged, so dev's own rows count, for any branch
# <head> is dev when local `dev` or `origin/dev` names it (a stale local dev, or a clone with none, merging origin/dev)
dev_into_main=0
if [ "$base" = "$(git rev-parse -q --verify 'main^{commit}')" ]; then
  for d in refs/heads/dev refs/remotes/origin/dev; do
    [ "$head" = "$(git rev-parse -q --verify "$d^{commit}")" ] && dev_into_main=1
  done
fi
: > "$work/approvals-head.tsv"
[ "$dev_into_main" = 0 ] || git show "$head:docs/decisions/contract-approvals.tsv" > "$work/approvals-head.tsv" 2> /dev/null || :

# approved <path> <symbol-or-law-id>: whether the owner approved this change for one of $branches. Option (a) of decision 022:
# a row `<path>\t<symbol-or-law-id>\t<branch>\t<date>\t<note>` in docs/decisions/contract-approvals.tsv as <base> has it,
# never as the branch has it, so a branch cannot approve itself. Option (b) (an owner-signed approval checked with
# `git verify-commit`/`git verify-tag` against an owner-only `allowed_signers`) replaces only this function.
# For dev into main, a row of dev's own file also counts, whatever branch it names.
approved() {
  local b
  awk -F'\t' -v p="$1" -v s="$2" 'NR > 1 && $1 == p && $2 == s { found = 1 } END { exit !found }' "$work/approvals-head.tsv" \
    && return 0
  for b in $branches; do
    awk -F'\t' -v p="$1" -v s="$2" -v b="$b" 'NR > 1 && $1 == p && $2 == s && $3 == b { found = 1 } END { exit !found }' \
      "$work/approvals.tsv" && return 0
  done
  return 1
}

bayan=""; no_dumper=0
# dumper: sets $bayan; 1 when <base>'s pinned bayan has no dump-contracts (a <base> from before this gate), after printing
# the skip line once
dumper() {
  [ "$no_dumper" = 0 ] || return 1
  [ -z "$bayan" ] || return 0
  if [ -n "${CONTRACT_DIFF_BAYAN:-}" ]; then
    bayan="$CONTRACT_DIFF_BAYAN"
    "$bayan" help dump-contracts > /dev/null 2>&1 || {
      echo "contract-diff-check: $bayan has no dump-contracts; set CONTRACT_DIFF_BAYAN to a driver that has it" >&2; exit 2; }
    return 0
  fi
  # the pin: the newest commit at or before <base> touching bootstrap/ on its first-parent line (same compiler, and cached
  # across dev tips; a change that came through a merge pins that merge, a commit on dev, not the side branch's commit)
  local pin
  pin="$(git rev-list -1 --first-parent "$base" -- bootstrap/)"; [ -n "$pin" ] || pin="$base"
  bayan="$(PINNED_BAYAN_REF="$pin" bash "$here/../pinned-bayan.sh")" || { echo "contract-diff-check: no pinned bayan for $pin" >&2; exit 2; }
  # skip only on the driver's own answer for an unknown help topic (src/driver/main.byn helpCommand); a crash, a missing
  # binary or any other message is an error, so a broken dumper cannot wave every `.byn` through
  local said
  said="$("$bayan" help dump-contracts 2>&1 > /dev/null)" && return 0
  if [ "$said" != 'bayan: unknown command `dump-contracts`; `bayan help` lists the commands' ]; then
    echo "contract-diff-check: $bayan help dump-contracts failed: $said" >&2; exit 2
  fi
  echo "contract-diff-check: skipped, $base_ref has no dump-contracts" >&2
  no_dumper=1; return 1
}

refused=0
tab="$(printf '\t')"
# report <verdict> <path> <symbol> <kind> <old> <new>
report() {
  local note=""
  case "$1" in
    (added|narrowed) ;;
    (*) if approved "$2" "$3"; then note=" (approved)"; else refused=1; fi ;;
  esac
  printf '%s %s %s %s: %s -> %s%s\n' "$1" "$2" "$3" "$4" "$5" "$6" "$note"
}

# dump <rev> <path> <out>: the contract lines of <path> at <rev>; 1 when it does not parse
dump() {
  local src="$work/src/$1/$2"
  mkdir -p "$(dirname "$src")" && git show "$1:$2" > "$src" && "$bayan" dump-contracts "$src" > "$3" 2> /dev/null
}

# compare <base-dump> <head-dump>: `<verdict>\t<symbol>\t<kind>\t<old>\t<new>` for each (symbol, kind) that differs
compare() {
  awk -F'\t' '
    { side = FILENAME == ARGV[1] ? 1 : 2; k = $1 "\t" $2; keys[k] = 1
      for (i = 3; i <= NF; i++) { if (!((k, side, $i) in has)) { has[k, side, $i] = 1; n[k, side]++; list[k, side] = list[k, side] (n[k, side] > 1 ? " && " : "") $i } }
    }
    END {
      for (k in keys) {
        nb = n[k, 1] + 0; nh = n[k, 2] + 0
        old = nb ? list[k, 1] : "-"; new = nh ? list[k, 2] : "-"
        if (nb == 0) { print "added\t" k "\t" old "\t" new; continue }
        if (nh == 0) { print "removed\t" k "\t" old "\t" new; continue }
        common = 0; orNew = 0
        for (c in has) {
          split(c, part, SUBSEP)
          if (part[1] != k) continue
          if (part[2] == 1 && ((k, 2, part[3]) in has)) common++
          if (part[2] == 2 && !((k, 1, part[3]) in has) && part[3] ~ /^\(\|\| /) orNew = 1
        }
        if (common == nb && common == nh) continue
        if (common == nb) v = "narrowed"
        else if (common == nh || orNew) v = "loosened"
        else v = "changed"
        print v "\t" k "\t" old "\t" new
      }
    }' "$1" "$2" | LC_ALL=C sort
}

# statement <file>: the law's `## Statement` text, whitespace runs collapsed; exit 1 when it has none
statement() {
  awk '
    /^## / { if (inside) exit; if ($0 ~ /^## Statement[ \t]*$/) { inside = 1; found = 1; next } }
    inside { text = text " " $0 }
    END { gsub(/[ \t\r]+/, " ", text); sub(/^ /, "", text); sub(/ $/, "", text); print text; exit !found }' "$1"
}

# approval rows land on dev through the owner's own commits; a merged diff may carry them only from dev into main. This
# refusal is never approvable.
if [ "$dev_into_main" = 0 ] && ! git diff --quiet "$mb" "$head" -- docs/decisions/contract-approvals.tsv; then
  printf '%s\n' "changed docs/decisions/contract-approvals.tsv <file> approvals: - -> -"; refused=1
fi
git diff --no-renames --name-only "$mb" "$head" -- '*.byn' 'docs/laws/*.md' > "$work/changed" \
  || { echo "contract-diff-check: git diff failed" >&2; exit 2; }
while IFS= read -r path; do
  case "$path" in
    # package.byn is a manifest (a `Package { ... }` value), not a module: it has no contracts and does not parse as one
    (tests/*|package.byn|*/package.byn) continue ;;
    (*.byn)
      : > "$work/base.tsv"; : > "$work/head.tsv"
      if git cat-file -e "$mb:$path" 2> /dev/null; then
        dumper || continue
        dump "$mb" "$path" "$work/base.tsv" || { report unparsed "$path" "<file>" "-" "base does not parse" "-"; continue; }
        if git cat-file -e "$head:$path" 2> /dev/null; then
          dump "$head" "$path" "$work/head.tsv" || { report unparsed "$path" "<file>" "-" "-" "head does not parse"; continue; }
        fi
      fi
      compare "$work/base.tsv" "$work/head.tsv" > "$work/verdicts"
      while IFS="$tab" read -r v sym kind old new; do
        report "$v" "$path" "$sym" "$kind" "$old" "$new"
      done < "$work/verdicts"
      ;;
    (docs/laws/*.md)
      name="${path#docs/laws/}"
      case "$name" in ([0-9][0-9][0-9]-*.md) ;; (*) continue ;; esac
      id="${name%%-*}"
      git cat-file -e "$mb:$path" 2> /dev/null || continue
      git show "$mb:$path" > "$work/law-base"
      old="$(statement "$work/law-base")" || continue
      if ! git cat-file -e "$head:$path" 2> /dev/null; then report removed "$path" "$id" statement "$old" "-"; continue; fi
      git show "$head:$path" > "$work/law-head"
      if ! new="$(statement "$work/law-head")"; then report removed "$path" "$id" statement "$old" "-"; continue; fi
      [ "$old" = "$new" ] || report changed "$path" "$id" statement "$old" "$new"
      ;;
  esac
done < "$work/changed"
exit $refused

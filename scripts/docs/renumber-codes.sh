#!/usr/bin/env bash
# Applies docs/specs/038-diagnostic-codes/038-map.tsv to the repository (spec 038 T5, T8) with tools/renumber-codes.byn.
#   scripts/docs/renumber-codes.sh [--root DIR]            dry run: counts, codes without a row, and what is left by hand
#   scripts/docs/renumber-codes.sh [--root DIR] --write    rewrites the tracked files; then the input blobs and trees of
#                                                          tests/cases/inputs get the names of their new contents
#   scripts/docs/renumber-codes.sh [--root DIR] --undo     the reverse of --write, for a throwaway checkout: the C# compiler of
#                                                          the weekly ddc job knows only the old numbers
#   scripts/docs/renumber-codes.sh [--root DIR] --prove REF   R5: with codes and hashes masked, the tracked and new files
#                                                          differ from those at REF only in the files it prints
#   scripts/docs/renumber-codes.sh --map-text              filter: rewrites the codes of standard input (to map the old
#                                                          compiler's JSON output before comparing it)
# 038-skip.txt names the paths it leaves alone. The result is not staged. Generated files are made again afterwards.
# The report is in tmp/renumber/. Exit 0 ok, 1 failed or a difference, 2 usage.
set -euo pipefail
export LC_ALL=C
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
usage() { echo "usage: scripts/docs/renumber-codes.sh [--root DIR] [--write | --undo | --prove REF | --map-text]" >&2; exit 2; }
die() { echo "renumber-codes: $*" >&2; exit 1; }
root="$repo"; mode=dry; ref=""; undo=""; extra_skips=""
while [ $# -gt 0 ]; do
  case "$1" in
    --root) [ $# -ge 2 ] || usage; root="$(cd "$2" && pwd)"; shift 2 ;;
    --skip) [ $# -ge 2 ] || usage; extra_skips="${extra_skips}${2}"$'\n'; shift 2 ;;
    --write) mode=write; shift ;;
    --undo) mode=write; undo=1; shift ;;
    --prove) [ $# -ge 2 ] || usage; mode=prove; ref="$2"; shift 2 ;;
    --map-text) mode=text; shift ;;
    *) usage ;;
  esac
done
cd "$root"
spec=docs/specs/038-diagnostic-codes
work="$root/tmp/renumber"; rm -rf "$work"; mkdir -p "$work"
tool() { bash "$repo/scripts/bayan-tool.sh" renumber-codes "$@"; }
grep -vE '^(#|$)' "$spec/038-skip.txt" > "$work/skip"
if [ -n "$extra_skips" ]; then printf '%s' "$extra_skips" >> "$work/skip"; fi
unskipped() { awk 'FILENAME == s { skip[++n] = $0; next } { for (i = 1; i <= n; i++) if (index($0, skip[i]) == 1) next; print }' s="$work/skip" "$work/skip" -; }
# A retired number stays: its row maps it to itself.
awk -F'\t' 'NR > 1 { print "BYN" $1 "\tBYN" ($2 == "retired" ? $1 : $2) }' "$spec/038-map.tsv" > "$work/codes.tsv"
if [ -n "$undo" ]; then awk -F'\t' '{ print $2 "\t" $1 }' "$work/codes.tsv" > "$work/undo.tsv"; mv "$work/undo.tsv" "$work/codes.tsv"; fi

if [ "$mode" = text ]; then
  cat > "$work/text"
  (cd "$work" && echo text | tool rewrite codes.tsv changed --write > /dev/null)
  cat "$work/text"; exit 0
fi

if [ "$mode" = prove ]; then
  # Every file of the two trees, the skipped ones too: history must not change either.
  git rev-parse -q --verify "$ref^{commit}" > /dev/null || die "no commit $ref"
  mkdir "$work/before"; git archive "$ref" | tar -x -C "$work/before"
  (cd "$work/before" && find . -type f | sed 's|^\./||' | sort | tool mask | sort) > "$work/before.tsv"
  { git -c core.quotePath=false ls-files -c -o --exclude-standard | sort -u | while IFS= read -r f; do if [ -f "$f" ] && [ ! -L "$f" ]; then printf '%s\n' "$f"; fi; done; } \
    | tool mask | sort > "$work/after.tsv"
  rm -rf "$work/before"
  comm -3 "$work/before.tsv" "$work/after.tsv" | sed 's/^	//' | cut -f1 | sort -u > "$work/differs"
  echo "renumber-codes: $(wc -l < "$work/before.tsv" | tr -d ' ') files before, $(wc -l < "$work/after.tsv" | tr -d ' ') after, $(wc -l < "$work/differs" | tr -d ' ') differ in more than codes"
  [ ! -s "$work/differs" ] || { cat "$work/differs"; exit 1; }
  exit 0
fi

# Applied twice, the table would move the new numbers again. TypeMismatch, old 2202, tells.
if grep -q '"BYN2300"' src/semantics/codes.byn; then
  [ -n "$undo" ] || die "the map is applied already"
else
  [ -z "$undo" ] || die "the map is not applied: nothing to undo"
fi
{ git -c core.quotePath=false grep -lEia 'byn[0-9]{4}|BYN[0-9][0-9x]+x' -- . || true; git -c core.quotePath=false ls-files | grep -iE 'byn[0-9]{4}' || true; } | sort -u | unskipped > "$work/files"
inputs=tests/cases/inputs
hashed() { tr '\n' '\0' | xargs -0 bash -c 'if command -v sha256sum > /dev/null 2>&1; then sha256sum "$@"; else shasum -a 256 "$@"; fi' _; }
write=""
if [ "$mode" = write ]; then
  write=--write
  # A few old input files never had the hash of their bytes as name (inputs/unrestored.txt): those keep their names.
  find "$inputs" -type f \( -path '*/files/*' -o -path '*/trees/*' \) | hashed \
    | awk '{ n = $2; sub(/.*\//, "", n); sub(/\.tsv$/, "", n); if (n != $1) print $2 }' > "$work/misnamed"
fi
tool rewrite "$work/codes.tsv" "$work/changed" $write < "$work/files" > "$work/report"
head -n 1 "$work/report"
grep '^no row: ' "$work/report" || true
echo "$(grep -c '^by hand: ' "$work/report" || true) ranges and patterns left by hand (tmp/renumber/report)"
cut -f2 "$work/changed" | grep "^$inputs/files/" > "$work/rehash" || true
echo "$(wc -l < "$work/rehash" | tr -d ' ') input blobs get a new name"
[ "$mode" = write ] || exit 0

# A blob is named by the hash of its bytes, and a tree names its blobs and trees: rename, rewrite the references, and
# start again with the trees that changed, until none does.
round=0
while [ -s "$work/rehash" ]; do
  round=$((round + 1)); [ "$round" -le 20 ] || die "the input trees do not settle"
  { grep -vxFf "$work/misnamed" "$work/rehash" || true; } > "$work/named"
  [ -s "$work/named" ] || break
  hashed < "$work/named" \
    | awk '{ n = $2; sub(/.*\//, "", n); sub(/\.tsv$/, "", n); if (n != $1) print n "\t" $1 }' | sort -u > "$work/hashes.tsv"
  [ -s "$work/hashes.tsv" ] || break
  { grep -rlE '(^|[^0-9a-f])[0-9a-f]{64}([^0-9a-f]|$)' tests/cases || true
    find "$inputs" -type f; } | sort -u | unskipped > "$work/files"
  tool rewrite "$work/hashes.tsv" "$work/changed-$round" --write < "$work/files" | head -n 1
  # Only a tree whose contents changed needs a new name; a renamed file is in the list too, and hashes to its name.
  cut -f2 "$work/changed-$round" | grep "^$inputs/trees/" > "$work/rehash" || true
done
[ -z "$undo" ] || { echo "renumber-codes: undone; make the generated files again (038-skip.txt)"; exit 0; }
echo "renumber-codes: written; make the generated files again (038-skip.txt), then --prove"

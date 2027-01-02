#!/usr/bin/env bash
# Allocate the next free ID across dev and every unmerged worker/feat/fix branch, so parallel branches stop colliding.
#   scripts/agents/alloc-id.sh q|rt|diag [--range 2000-3999 | --group 330 [--digit 0|1|2]] --for <note>
# Prints the ID. Kinds:
#   q     question number: `### Q<n>` and `<n>. **` in docs/bayan-questions.md
#   rt    runtime version: BYN_RUNTIME_VERSION in runtime/bayan-rt.h, rows `{<n>,` in runtime/tests/runtime-version.c
#   diag  BYN code in --range (required): BYNnnnn in docs/diagnostics-allocated.txt and src/semantics/codes.byn
#         With --group, a number of the scheme of spec 038 instead: the lowest free one of that tens group of
#         diagnostic-groups.tsv. Digits 3-9 run, and 1-9 in an old-spelling or lint group (x8xx, x9xx outside area 9). --digit
#         asks for 0 (the general error), 1 ("no such X") or 2 ("X twice, or in conflict"), which are never given unasked.
#         Until the renumbering (T8) it is the `new` column of the code's row in 038-map.tsv, and --range gives `old`.
# The other answers are max over the refs (read with `git show <ref>:<file>`, no checkout) and over the reservations, plus one.
# Reservations are appended as `<kind> <id> <note> <date>` to <git-common-dir>/bayan-id-reservations (never committed),
# under a mkdir lock, so two calls never return the same ID. Exit 0 ok, 2 usage or git error.
set -uo pipefail
usage() { echo "usage: scripts/agents/alloc-id.sh q|rt|diag [--range LO-HI | --group NNN [--digit 0|1|2]] --for <note>" >&2; exit 2; }
[ $# -ge 3 ] || usage
kind="$1"; shift; range=""; note=""; group=""; digit=""
while [ $# -gt 0 ]; do
  case "$1" in
    --range) [ $# -ge 2 ] || usage; range="$2"; shift 2 ;;
    --group) [ $# -ge 2 ] || usage; group="$2"; shift 2 ;;
    --digit) [ $# -ge 2 ] || usage; digit="$2"; shift 2 ;;
    --for) [ $# -ge 2 ] || usage; note="$2"; shift 2 ;;
    *) usage ;;
  esac
done
[ -n "$note" ] || usage
lo=0; hi=0
case "$kind" in
  q|rt) ;;
  diag) if [ -n "$group" ]; then
          [ -z "$range" ] || usage
          case "$group" in ([0-9][0-9][0-9]) ;; (*) usage ;; esac
          case "$digit" in (""|0|1|2) ;; (*) usage ;; esac
          kind=group
        else case "$range" in ([0-9]*-[0-9]*) lo="${range%-*}"; hi="${range#*-}" ;; (*) usage ;; esac; fi ;;
  *) usage ;;
esac
[ "$kind" = group ] || [ -z "$group$digit" ] || usage
git rev-parse --git-dir > /dev/null 2>&1 || { echo "alloc-id: not in a git repo" >&2; exit 2; }
common="$(cd "$(git rev-parse --git-common-dir)" && pwd)"
res="$common/bayan-id-reservations"
if command -v flock > /dev/null 2>&1; then
  lock="$common/bayan-id-reservations.flock"
  exec 9>"$lock"
  if ! flock -w 30 9; then
    echo "alloc-id: lock $lock held too long; check if another alloc-id.sh is stuck" >&2; exit 2
  fi
else
  lock="$common/bayan-id-reservations.lock"
  i=0
  until mkdir "$lock" 2> /dev/null; do
    i=$((i + 1))
    if [ $i -gt 300 ]; then  # a stale lock (killed holder) older than 30 s
      echo "alloc-id: lock $lock held too long; remove it if no alloc-id.sh is running" >&2; exit 2
    fi
    sleep 0.1
  done
  trap 'rmdir "$lock" 2> /dev/null' EXIT
fi

refs="$(git for-each-ref --format='%(refname)' refs/heads/worker refs/heads/feat refs/heads/fix refs/heads/dev)"
# show <file>: the file at every ref (a ref without it contributes nothing)
show() { local r; for r in $refs; do git show "$r:$1" 2> /dev/null; done; }
# group: every new number of the map, every number that is or was retired, every live code once the map is applied, and the
# reservations. The map is applied when TypeMismatch, old 2202, has its new number in the sources.
if [ "$kind" = group ]; then
  s=docs/specs/038-diagnostic-codes
  groups="$(show "scripts/docs/data/diagnostic-groups.tsv" | cut -f1)"
  grep -qxF "$group" <<<"$groups" || { echo "alloc-id: $group is no group of scripts/docs/data/diagnostic-groups.tsv" >&2; exit 1; }
  taken="$( { show "$s/038-map.tsv" | awk -F'\t' '$2 == "retired" { print $1; next } $2 ~ /^[0-9]+$/ { print $2 }'
              show docs/diagnostics-allocated.txt | sed -n 's/^retired BYN\([0-9]*\).*/\1/p'
              src="$(show src/semantics/codes.byn; show src/parser/codes.byn; show src/lexer/diagnostics.byn)"
              case "$src" in (*'"BYN2300"'*) printf '%s\n' "$src" | grep -o '"BYN[0-9]\{4\}"' | tr -dc '0-9\n'
                show docs/diagnostics-allocated.txt | grep -o 'BYN[0-9]\{4\}' | sed 's/BYN//' ;; esac
              [ -f "$res" ] && awk '$1 == "group" { print $2 }' "$res"; } | sort -u)"
  case "$digit:$group" in
    (:9*) digits="3 4 5 6 7 8 9" ;;
    (:?[89]?) digits="1 2 3 4 5 6 7 8 9" ;;
    (:*) digits="3 4 5 6 7 8 9" ;;
    (*:9*) digits="$digit" ;;
    (*:?[89]?) echo "alloc-id: group $group has no reserved digits; leave out --digit" >&2; exit 1 ;;
    (*) digits="$digit" ;;
  esac
  for d in $digits; do
    grep -qxF "$group$d" <<<"$taken" && continue
    printf 'group %s %s %s\n' "$group$d" "$note" "$(date +%F)" >> "$res"
    echo "$group$d"; exit 0
  done
  echo "alloc-id: group $group has no free number${digit:+ with last digit $digit}" >&2; exit 1
fi
maxof() { LC_ALL=C sort -n | tail -1; }

case "$kind" in
  q)
    cur="$(show docs/bayan-questions.md | sed -n -e 's/^### Q\([0-9][0-9]*\).*/\1/p' -e 's/^\([0-9][0-9]*\)\. \*\*.*/\1/p' | maxof)" ;;
  rt)
    cur="$( { show runtime/bayan-rt.h | sed -n 's/^#define BYN_RUNTIME_VERSION \([0-9][0-9]*\).*/\1/p'
              show runtime/tests/runtime-version.c | sed -n 's/^ *{\([0-9][0-9]*\),.*/\1/p'; } | maxof)" ;;
  diag)
    cur="$( { show docs/diagnostics-allocated.txt; show src/semantics/codes.byn; } | grep -o 'BYN[0-9]\{4\}' | sed 's/BYN//' \
            | awk -v lo="$lo" -v hi="$hi" '$1 + 0 >= lo && $1 + 0 <= hi' | maxof)" ;;
esac
rcur=""
[ -f "$res" ] && rcur="$(awk -v k="$kind" -v lo="$lo" -v hi="$hi" '$1 == k && ($1 != "diag" || ($2 + 0 >= lo && $2 + 0 <= hi)) { print $2 }' "$res" | maxof)"
cur="$(printf '%s\n%s\n' "${cur:-0}" "${rcur:-0}" | maxof)"
if [ "$kind" = diag ] && [ "$cur" -lt "$lo" ]; then next="$lo"; else next=$((cur + 1)); fi
if [ "$kind" = diag ] && [ "$next" -gt "$hi" ]; then echo "alloc-id: range $range is full" >&2; exit 1; fi
printf '%s %s %s %s\n' "$kind" "$next" "$note" "$(date +%F)" >> "$res"
echo "$next"

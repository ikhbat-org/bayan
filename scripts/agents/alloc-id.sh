#!/usr/bin/env bash
# Allocate the next free ID across dev and every unmerged worker/feat/fix branch, so parallel branches stop colliding.
#   scripts/agents/alloc-id.sh q|rt|diag [--range 2000-3999] --for <note>
# Prints the ID. Kinds:
#   q     question number: `### Q<n>` and `<n>. **` in docs/bayan-questions.md
#   rt    runtime version: BYN_RUNTIME_VERSION in runtime/bayan-rt.h, rows `{<n>,` in runtime/tests/runtime-version.c
#   diag  BYN code in --range (required): BYNnnnn in docs/diagnostics-allocated.txt and src/semantics/codes.byn
# The answer is max over the refs (read with `git show <ref>:<file>`, no checkout) and over the reservations, plus one.
# Reservations are appended as `<kind> <id> <note> <date>` to <git-common-dir>/bayan-id-reservations (never committed),
# under a mkdir lock, so two calls never return the same ID. Exit 0 ok, 2 usage or git error.
set -uo pipefail
usage() { echo "usage: scripts/agents/alloc-id.sh q|rt|diag [--range LO-HI] --for <note>" >&2; exit 2; }
[ $# -ge 3 ] || usage
kind="$1"; shift; range=""; note=""
while [ $# -gt 0 ]; do
  case "$1" in
    --range) [ $# -ge 2 ] || usage; range="$2"; shift 2 ;;
    --for) [ $# -ge 2 ] || usage; note="$2"; shift 2 ;;
    *) usage ;;
  esac
done
[ -n "$note" ] || usage
lo=0; hi=0
case "$kind" in
  q|rt) ;;
  diag) case "$range" in ([0-9]*-[0-9]*) lo="${range%-*}"; hi="${range#*-}" ;; (*) usage ;; esac ;;
  *) usage ;;
esac
git rev-parse --git-dir > /dev/null 2>&1 || { echo "alloc-id: not in a git repo" >&2; exit 2; }
common="$(cd "$(git rev-parse --git-common-dir)" && pwd)"
res="$common/bayan-id-reservations"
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

refs="$(git for-each-ref --format='%(refname)' refs/heads/worker refs/heads/feat refs/heads/fix refs/heads/dev)"
# show <file>: the file at every ref (a ref without it contributes nothing)
show() { local r; for r in $refs; do git show "$r:$1" 2> /dev/null; done; }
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

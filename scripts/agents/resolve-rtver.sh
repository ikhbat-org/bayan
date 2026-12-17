#!/usr/bin/env bash
# Resolves a merge of dev into a worker branch whose only runtime conflicts are BYN_RUNTIME_VERSION in
# runtime/bayan-rt.h and rows `{<n>, ...}` of runtime/tests/runtime-version.c (when both sides took the same number,
# only the rows conflict). Run it with the merge stopped (MERGE_HEAD set).
#   scripts/agents/resolve-rtver.sh <worktree> <worker-id>
# ours = the branch, theirs = dev. When the branch's number is not above dev's, it takes a fresh number from
# scripts/agents/alloc-id.sh rt. The rows conflict resolves to dev's rows, then the branch's rows renumbered.
# Exit 0 resolved (files rewritten, not staged), 1 a conflict block is anything else, 2 usage.
# Shell and awk, not a Bayān program in tools/ (decision 012 §1): it runs in the middle of a landing, while the
# tree being landed may not build, so the landing must not depend on the compiler it lands.
set -uo pipefail
[ $# -eq 2 ] || { echo "usage: scripts/agents/resolve-rtver.sh <worktree> <worker-id>" >&2; exit 2; }
wt=$1 wid=$2
here="$(cd "$(dirname "$0")" && pwd)"
h="$wt/runtime/bayan-rt.h" v="$wt/runtime/tests/runtime-version.c"
[ -f "$h" ] || { echo "resolve-rtver: no $h" >&2; exit 2; }
# The conflict-block reader shared by the awk programs: st is "" outside a block, o (ours), b (base) or t (theirs).
blocks='
/^<<<<<<< / { st = "o"; no = 0; nt = 0; next }
st != "" && /^\|\|\|\|\|\|\| / { st = "b"; next }
st != "" && /^=======$/ { st = "t"; next }
st != "" && /^>>>>>>> / { st = ""; endblock(); next }
st == "o" { o[++no] = $0; next }
st == "t" { t[++nt] = $0; next }
st == "b" { next }
'
# Every conflict block in bayan-rt.h must be one version line a side.
chk=$(awk '
function endblock(  i, oc, tc) {
  oc = 0; tc = 0
  for (i = 1; i <= no; i++) if (o[i] ~ /[^ \t]/) { if (o[i] !~ /^#define BYN_RUNTIME_VERSION [0-9]+$/) bad = 1; oc++ }
  for (i = 1; i <= nt; i++) if (t[i] ~ /[^ \t]/) { if (t[i] !~ /^#define BYN_RUNTIME_VERSION [0-9]+$/) bad = 1; tc++ }
  if (oc != 1 || tc != 1) bad = 1
}
'"$blocks"'
END { if (bad) print "bad" }' "$h")
[ "$chk" != bad ] || { echo "resolve-rtver: bayan-rt.h conflict is not only the version"; exit 1; }
# ours and theirs from the merge's two sides (both sides may have taken the same number: then only the rows conflict)
ver() { git -C "$wt" show "$1:runtime/bayan-rt.h" 2> /dev/null | sed -n 's/^#define BYN_RUNTIME_VERSION \([0-9][0-9]*\)$/\1/p' | head -1; }
ours=$(ver HEAD) theirs=$(ver MERGE_HEAD)
[ -n "$ours" ] && [ -n "$theirs" ] || { echo "resolve-rtver: no merge in progress, or no BYN_RUNTIME_VERSION on a side"; exit 1; }
new=$ours
if [ "$ours" -le "$theirs" ]; then
  new=$(cd "$wt" && bash "$here/alloc-id.sh" rt --for "$wid renumbered from $ours") || { echo "resolve-rtver: alloc-id failed"; exit 1; }
fi
tmp="$h.rtver.$$"
awk -v new="$new" '
function endblock() { print "#define BYN_RUNTIME_VERSION " new }
'"$blocks"'
/^#define BYN_RUNTIME_VERSION [0-9]+$/ { print "#define BYN_RUNTIME_VERSION " new; next }
{ print }' "$h" > "$tmp" && cat "$tmp" > "$h"; rm -f "$tmp"
# renum(line): `{ours, ` at the start of a row (after blanks) becomes `{new, `
renum='
function renum(s,  p, pre) {
  p = index(s, "{" ours ", "); if (p == 0) return s
  pre = substr(s, 1, p - 1); if (pre ~ /[^ \t]/) return s
  return pre "{" new ", " substr(s, p + length("{" ours ", "))
}'
if [ -f "$v" ] && grep -q '^<<<<<<< ' "$v"; then
  tmp="$v.rtver.$$"
  awk -v ours="$ours" -v new="$new" "$renum"'
function isrow(s) { return s !~ /[^ \t]/ || s ~ /^[ \t]*\{[0-9]+, / }
function endblock(  i) {
  for (i = 1; i <= no; i++) if (!isrow(o[i])) bad = 1
  for (i = 1; i <= nt; i++) if (!isrow(t[i])) bad = 1
  for (i = 1; i <= nt; i++) print t[i]
  for (i = 1; i <= no; i++) print renum(o[i])
}
'"$blocks"'
{ print }
END { if (bad) exit 1 }' "$v" > "$tmp" || { rm -f "$tmp"; echo "resolve-rtver: runtime-version.c conflict is not only rows"; exit 1; }
  cat "$tmp" > "$v"; rm -f "$tmp"
elif [ -f "$v" ] && [ "$new" != "$ours" ]; then
  tmp="$v.rtver.$$"
  awk -v ours="$ours" -v new="$new" "$renum"'
{ print renum($0) }' "$v" > "$tmp" && cat "$tmp" > "$v"; rm -f "$tmp"
fi
echo "resolve-rtver: runtime version $ours -> $new (dev $theirs)"

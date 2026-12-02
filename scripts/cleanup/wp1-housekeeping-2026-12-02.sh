#!/usr/bin/env bash
# what: wp1 housekeeping the owner chose on 2026-12-02 (docs/decisions/2026-12-02-014-owner-picks-028-020.md, item 8):
#       1. remove `autoMemoryReclaim` and `sparseVhd` from the `[wsl2]` section of wp1's C:/Users/Sy/.wslconfig
#          (a copy is kept beside it as .wslconfig.bak-2026-12-02); it takes effect at the next `wsl --shutdown`,
#          which this script does not run;
#       2. delete the spec 020 T13 store ~/bayan-t13-store-d7aacc761 in wp1's Debian WSL.
# usage: bash scripts/cleanup/wp1-housekeeping-2026-12-02.sh [--execute] [--delete-store]
#        dry run by default; --execute edits .wslconfig; section 2 also needs --delete-store (irreversible).
#        Run from a checkout on dev.
set -euo pipefail
execute=0; store=0
for a in "$@"; do
  case "$a" in (--execute|-e) execute=1 ;; (--delete-store) store=1 ;; (*) echo "usage: $0 [--execute] [--delete-store]" >&2; exit 2 ;; esac
done
branch=$(git rev-parse --abbrev-ref HEAD)
[ "$branch" = dev ] || { echo "refuse: run from a checkout on dev (here: $branch)." >&2; exit 2; }
failed=0

echo "== 1. wp1 .wslconfig: autoMemoryReclaim, sparseVhd"
ssh wp1 "pwsh -NoProfile -Command -" <<EOF 2>&1 | grep -v -E 'post-quantum|store now|pq.html' || failed=1
\$f = 'C:/Users/Sy/.wslconfig'
if (-not (Test-Path \$f)) { 'skip:  .wslconfig not found'; exit 0 }
\$lines = Get-Content \$f
\$hit = \$lines | Where-Object { \$_ -match '^\s*(autoMemoryReclaim|sparseVhd)\s*=' }
if (-not \$hit) { 'skip:  neither key is set'; exit 0 }
if ($execute -eq 1) {
  Copy-Item \$f "\$f.bak-2026-12-02" -Force
  \$lines | Where-Object { \$_ -notmatch '^\s*(autoMemoryReclaim|sparseVhd)\s*=' } | Set-Content \$f
  \$hit | ForEach-Object { "removed: \$_" }
  'takes effect at the next wsl --shutdown (not run here)'
} else {
  \$hit | ForEach-Object { "would remove: \$_" }
}
EOF

echo "== 2. WSL ~/bayan-t13-store-d7aacc761"
ssh wp1 "wsl -d Debian -- bash -s -- $execute $store" <<'EOF' 2>&1 | grep -v -E 'post-quantum|store now|pq.html' || failed=1
set -u
execute=$1; store=$2
d="$HOME/bayan-t13-store-d7aacc761"
if [ ! -d "$d" ]; then echo "skip:  $d gone"
elif pgrep -f '^.*bayan-t13-store-d7aacc761' >/dev/null; then echo "refuse: a process names $d; left alone"; exit 1
elif [ "$execute" = 1 ] && [ "$store" = 1 ]; then rm -rf -- "$d"; echo "removed $d"
else echo "would remove $d ($(du -sh "$d" | cut -f1)); needs --execute --delete-store"; fi
echo "== remaining"
df -h "$HOME" | tail -1
EOF

if [ "$execute" = 1 ] && [ "$failed" = 1 ]; then exit 1; fi
exit 0

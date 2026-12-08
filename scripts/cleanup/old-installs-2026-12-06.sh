#!/usr/bin/env bash
# what: removes installed Bayān releases older than the one ~/.local/bin/bayan points at
#   (~/.local/opt/bayan-<version>-macos-arm64 for 0.3.1, 0.3.3-dev, 0.4.1, 0.4.2, 0.4.3 as of 2026-12-06).
# Kept on purpose: the directory ~/.local/bin/bayan and ~/.local/bin/bayan-lsp link into (0.4.4 today).
# usage: bash scripts/cleanup/old-installs-2026-12-06.sh [--execute|-e]
#   Dry run by default.
set -euo pipefail

execute=0
for a in "$@"; do
  case "$a" in
    --execute|-e) execute=1 ;;
    *) printf 'unknown flag: %s\n' "$a"; exit 2 ;;
  esac
done

opt="$HOME/.local/opt"
live=$(readlink "$HOME/.local/bin/bayan" || true)
live=${live%/bayan}
lsp=$(readlink "$HOME/.local/bin/bayan-lsp" || true)
lsp=${lsp%/bayan-lsp}
if [ -z "$live" ] || [ ! -d "$live" ]; then
  printf 'refuse: ~/.local/bin/bayan does not link into an installed release.\n'; exit 1
fi

for v in 0.3.1 0.3.3-dev 0.4.1 0.4.2 0.4.3; do
  p="$opt/bayan-$v-macos-arm64"
  [ -e "$p" ] || { printf 'skip:  %s gone\n' "$p"; continue; }
  if [ "$p" = "$live" ] || [ "$p" = "$lsp" ]; then printf 'keep:  %s (linked from ~/.local/bin)\n' "$p"; continue; fi
  if [ $execute = 1 ]; then rm -rf -- "$p"; printf 'removed %s\n' "$p"
  else printf 'would remove %s (%s)\n' "$p" "$(du -sh "$p" | cut -f1)"; fi
done

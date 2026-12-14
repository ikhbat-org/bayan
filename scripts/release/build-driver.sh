#!/usr/bin/env bash
# Builds src/driver with the pinned bayan (PINNED_BAYAN_REF, default HEAD: the commit being released) into the path given as
# $1. Run from anywhere; the build runs in the repository root. Used by memory-gate.sh and the release.yml job leak-check.
set -uo pipefail
[ $# = 1 ] || { echo "usage: $0 <output path>" >&2; exit 2; }
out=$1
case "$out" in /*) ;; *) out="$PWD/$out" ;; esac
cd "$(dirname "${BASH_SOURCE[0]}")/../.."
mkdir -p "$(dirname "$out")"
pinned="$(PINNED_BAYAN_REF="${PINNED_BAYAN_REF:-HEAD}" bash scripts/pinned-bayan.sh)" \
  && "$pinned" build --mode safe --package src -o "$out" src/driver

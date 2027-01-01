#!/usr/bin/env bash
# Builds the self-hosted compiler from the bootstrap with no .NET (spec 019 R24, T40).
#   bash scripts/bootstrap-build.sh [--out DIR] [--cache] [--split-c]
# Stage 0: bootstrap/bayan.c + bootstrap/bayan-rt.c with a C compiler ($CC, else cc, else zig cc), the flags of README.md
#          (the `safe` ones of src/driver/cc.byn, with zig's -mcpu=baseline); -lshell32 instead of -lm on Windows, as runtime/tests/run.sh.
# Stage 1: stage 0 builds src/driver: `<stage0> build --mode safe --package src -o <stage1> src/driver`, as scripts/test.sh.
# DIR (default <root>/tmp/bootstrap-build) gets bayan-stage0 and bayan-stage1 (.exe on Windows) and the stage logs. Prints
# the stage-1 path on success; exit 1 names the failed stage, 2 is a usage error, no C compiler, or a zig other than .zig-version's.
# --cache keeps stage 1 through scripts/stage1-cache.sh in <root>/tmp/stage1-cache/<key> (the 3 newest), the key being `git rev-parse HEAD:<dir>` for src, bootstrap,
# lib and runtime and the C compiler's identity (ci.yml keys its cache on the same trees); a hit copies it to DIR with no build. A tree
# with uncommitted changes under those directories bypasses the cache, neither reading nor writing it. bash 3.2.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$root" || exit 2

out="$root/tmp/bootstrap-build"; usecache=0; splitc=0
while [ $# -gt 0 ]; do
  case "$1" in
    (--out) [ $# -ge 2 ] && [ -n "$2" ] || { echo "bootstrap-build.sh: --out expects a directory" >&2; exit 2; }; out=$2; shift 2 ;;
    (--cache) usecache=1; shift ;;
    (--split-c) splitc=1; shift ;;
    (*) echo "bootstrap-build.sh: unexpected argument '$1' (--out DIR, --cache, --split-c)" >&2; exit 2 ;;
  esac
done

exe=""; lib=-lm
case "$(uname -s)" in (MINGW*|MSYS*|CYGWIN*) exe=.exe; lib=-lshell32 ;; esac

if [ -n "${CC:-}" ]; then cc=($CC)
elif [ -z "$exe" ] && command -v cc >/dev/null 2>&1; then cc=(cc)
elif command -v zig >/dev/null 2>&1; then cc=(zig cc)
elif command -v cc >/dev/null 2>&1; then cc=(cc)
else echo "bootstrap-build.sh: no C compiler: set CC, or install cc or zig" >&2; exit 2
fi
# A zig on PATH must be the pinned one (.zig-version), checked before anything builds (owner 2026-12-15): stage 0 may build with
# it, and stage 1 does (src/driver/cc.byn takes zig before cc) unless BAYAN_CC names another compiler. BOOTSTRAP_ZIG_ANY=1
# accepts another version.
if [ -z "${BAYAN_CC:-}" ] && [ "${BOOTSTRAP_ZIG_ANY:-}" != 1 ] && command -v zig >/dev/null 2>&1; then
  bash "$root/scripts/hosts/env-check.sh" --zig >&2 \
    || { echo "bootstrap-build.sh: the zig check failed (above); set BOOTSTRAP_ZIG_ANY=1 to build with this zig" >&2; exit 2; }
fi
# zig cc tunes for the build machine unless told otherwise; a compiler other machines run must not (Q1322, CI run 47534062117).
ccname="${cc[0]##*/}"; ccname="$(printf '%s' "${ccname##*\\}" | tr 'A-Z' 'a-z')"
case "${ccname%.exe}" in (zig) cc+=(-mcpu=baseline) ;; esac

mkdir -p "$out" || exit 2
s0="$out/bayan-stage0$exe"; s1="$out/bayan-stage1$exe"
rm -f "$s0" "$s1"

sc="$root/scripts/stage1-cache.sh"; ckey=""
s0_opt="$(bash "$sc" stage0-opt "${cc[0]}")"
[ $usecache = 0 ] || ckey="$(bash "$sc" key)" || ckey=""
if [ -n "$ckey" ] && bash "$sc" get "$ckey" "$s1"; then echo "$s1"; exit 0; fi

if ! "${cc[@]}" -std=c11 "$s0_opt" -DBYN_NDEBUG -fwrapv -ffp-contract=off bootstrap/bayan.c bootstrap/bayan-rt.c "$lib" -o "$s0" >"$out/stage0.log" 2>&1; then
  echo "bootstrap-build.sh: stage 0 failed (C compile of bootstrap/bayan.c); log: $out/stage0.log" >&2; exit 1
fi
s1_extra=(); [ $splitc = 1 ] && s1_extra=(--split-c)
if ! "$s0" build --mode safe --package src ${s1_extra[@]+"${s1_extra[@]}"} -o "$s1" src/driver >"$out/stage1.log" 2>&1; then
  echo "bootstrap-build.sh: stage 1 failed (stage 0 building src/driver); log: $out/stage1.log" >&2; exit 1
fi
[ -z "$ckey" ] || bash "$sc" put "$ckey" "$s1"
echo "$s1"

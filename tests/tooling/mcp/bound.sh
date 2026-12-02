#!/usr/bin/env bash
# The bayan-mcp memory bound (plan 021 T4, docs/memory-leaks.md): a session of 2,000 requests, `server/discover`, `tools/list` and
# `tools/call` `explain` in turn, every one answered without an error, keeps the server's peak resident set under 8 MiB and within
# 1 MiB of a 200-request session's, so nothing a request allocates outlives its arena. scripts/release/peak-rss.sh samples the server
# process alone (not the `bayan explain` children).
# Measured on macOS arm64 (2026-12-02, bayan 0.4.3 stage 1): 1,728 KB for 200 requests, 1,776 KB for 2,000.
# BAYAN_MCP and BAYAN_EXE as for replay.sh; unset, the server is built into tmp/mcp-bound-build/. Exit 0 within the bound, 1 past it.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
bound=8192 growth=1024
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/mcp-bound.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

if [ -z "${BAYAN_EXE:-}" ]; then BAYAN_EXE="$(bash "$root/scripts/bootstrap-build.sh")"; fi
export BAYAN_EXE
server="${BAYAN_MCP:-}"
if [ -z "$server" ]; then
  mkdir -p "$root/tmp/mcp-bound-build"; server="$root/tmp/mcp-bound-build/bayan-mcp"
  (cd "$root" && "$BAYAN_EXE" build --package tools/mcp/src -o "$server" tools/mcp/src/app) > "$tmp/build.log" 2>&1 \
    || fail "the server did not build: $(tail -5 "$tmp/build.log")"
fi

meta='"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}'
# Writes $1 requests, the three kinds in turn, to $2.
session() {
  local i=0 m
  while [ $i -lt "$1" ]; do
    case $((i % 3)) in
      (0) m="\"server/discover\",\"params\":{$meta}" ;;
      (1) m="\"tools/list\",\"params\":{$meta}" ;;
      (*) m="\"tools/call\",\"params\":{$meta,\"name\":\"explain\",\"arguments\":{\"code\":\"BYN0001\"}}" ;;
    esac
    printf '{"jsonrpc":"2.0","id":%d,"method":%s}\n' $i "$m"
    i=$((i + 1))
  done > "$2"
}
# The peak resident set in KB of the server answering $1 requests; every one answered, none an error.
peak() {
  session "$1" "$tmp/in$1"
  sh "$root/scripts/release/peak-rss.sh" "$tmp/r$1" "$tmp" sh -c "exec \"\$0\" < in$1 > out$1" "$server" \
    || fail "the server exited $(cut -d' ' -f1 "$tmp/r$1") on $1 requests"
  [ "$(wc -l < "$tmp/out$1" | tr -d ' ')" = "$1" ] || fail "$1 requests got $(wc -l < "$tmp/out$1" | tr -d ' ') replies"
  ! grep -q '"isError":true\|"error":{' "$tmp/out$1" || fail "a reply to the $1 requests is an error: $(grep -m1 'isError":true\|"error":{' "$tmp/out$1" | cut -c1-300)"
  cut -d' ' -f2 "$tmp/r$1"
}
small="$(peak 200)"; large="$(peak 2000)"
echo "bound.sh: peak resident set $small KB for 200 requests, $large KB for 2,000 (bound $bound KB, growth under $growth KB)"
[ "$large" -gt 0 ] || fail "no sample of the server's resident set was taken"
[ "$large" -lt $bound ] || fail "2,000 requests peaked at $large KB, past $bound KB"
[ $((large - small)) -lt $growth ] || fail "the peak grew by $((large - small)) KB from 200 to 2,000 requests"

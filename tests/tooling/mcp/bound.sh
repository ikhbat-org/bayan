#!/usr/bin/env bash
# The bayan-mcp and `bayan mcp` memory bound (plan 021 T4, docs/memory-leaks.md): a session of 2,000 requests, `server/discover`,
# `tools/list` and `tools/call` `explain` in turn, every one answered without an error, keeps both `bayan-mcp` and the `"$BAYAN_EXE" mcp`
# relay shim's peak resident set at or under 8 MiB and within 1 MiB of a 200-request session's, so nothing a request allocates
# outlives its arena. scripts/release/peak-rss.sh samples the measured process alone.
# Measured on macOS arm64 (2026-12-02, bayan 0.4.3 stage 1): 1,744 KB for 200 requests, 1,776 KB for 2,000; 3,760 KB for 100 blank
# lines of 1 MB (189,088 KB when the reader allocated a buffer per line).
# BAYAN_MCP and BAYAN_EXE as for replay.sh; unset, the server is built into this run's tmp/mcp-bound.XXXXXX/
# (removed when it ends). Exit 0 within the bound, 1 past it.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
bound=8192 growth=1024
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) bound=16384 ;; esac
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/mcp-bound.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

if [ -z "${BAYAN_EXE:-}" ]; then BAYAN_EXE="$(bash "$root/scripts/bootstrap-build.sh")"; fi
export BAYAN_EXE
server="${BAYAN_MCP:-}"
if [ -z "$server" ]; then
  server="$tmp/bayan-mcp"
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
      (*) m="\"tools/call\",\"params\":{$meta,\"name\":\"explain\",\"arguments\":{\"code\":\"BYN1005\"}}" ;;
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

# Drive 200 and 2,000 requests through `"$BAYAN_EXE" mcp` (relaying to $server): <= 8 MiB peak, < 1 MiB growth.
peak_driver() {
  [ -f "$tmp/in$1" ] || session "$1" "$tmp/in$1"
  BAYAN_MCP="$server" sh "$root/scripts/release/peak-rss.sh" "$tmp/rd$1" "$tmp" sh -c "exec \"\$0\" mcp < in$1 > outd$1" "$BAYAN_EXE" \
    || fail "bayan mcp exited $(cut -d' ' -f1 "$tmp/rd$1") on $1 requests"
  [ "$(wc -l < "$tmp/outd$1" | tr -d ' ')" = "$1" ] || fail "bayan mcp: $1 requests got $(wc -l < "$tmp/outd$1" | tr -d ' ') replies"
  ! grep -q '"isError":true\|"error":{' "$tmp/outd$1" || fail "bayan mcp: a reply to the $1 requests is an error: $(grep -m1 'isError":true\|"error":{' "$tmp/outd$1" | cut -c1-300)"
  cut -d' ' -f2 "$tmp/rd$1"
}
dsmall="$(peak_driver 200)"; dlarge="$(peak_driver 2000)"
echo "bound.sh: bayan mcp peak resident set $dsmall KB for 200 requests, $dlarge KB for 2,000 (bound $bound KB, growth under $growth KB)"
[ "$dlarge" -gt 0 ] || fail "no sample of bayan mcp's resident set was taken"
[ "$dlarge" -le $bound ] || fail "bayan mcp: 2,000 requests peaked at $dlarge KB, past $bound KB"
[ $((dlarge - dsmall)) -lt $growth ] || fail "bayan mcp: the peak grew by $((dlarge - dsmall)) KB from 200 to 2,000 requests"

# 100 blank lines of 1,000,000 spaces each, then one request: the reader skips them in one reused line buffer, so the peak stays
# under the same bound (a buffer per skipped line would keep about 100 MB in the request's arena).
i=0
while [ $i -lt 100 ]; do head -c 1000000 < /dev/zero | tr '\0' ' '; echo; i=$((i + 1)); done > "$tmp/blank"
printf '{"jsonrpc":"2.0","id":1,"method":"server/discover","params":{%s}}\n' "$meta" >> "$tmp/blank"
sh "$root/scripts/release/peak-rss.sh" "$tmp/rblank" "$tmp" sh -c "exec \"\$0\" < blank > outblank" "$server" \
  || fail "the server exited $(cut -d' ' -f1 "$tmp/rblank") on the blank lines"
grep -q '"id":1,"result":{"resultType":"complete","supportedVersions"' "$tmp/outblank" && [ "$(wc -l < "$tmp/outblank" | tr -d ' ')" = 1 ] \
  || fail "the request after the blank lines was not answered alone: $(cut -c1-300 "$tmp/outblank")"
blank="$(cut -d' ' -f2 "$tmp/rblank")"
echo "bound.sh: peak resident set $blank KB for 100 blank lines of 1 MB and a request (bound $bound KB)"
[ "$blank" -gt 0 ] && [ "$blank" -lt $bound ] || fail "100 blank lines of 1 MB peaked at $blank KB, past $bound KB"

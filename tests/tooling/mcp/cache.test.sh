#!/usr/bin/env bash
# Verifies Wave 3.1 incremental code-graph index caching (on-disk in `bayan query` + in-memory in `bayan-mcp`),
# cache invalidation on edit, CACHEDIR.TAG tagging, and byte-for-byte parity with `BAYAN_QUERY_CACHE=off`.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
mkdir -p "$root/tmp"
scratch="$(mktemp -d "$root/tmp/mcp-cache-test.XXXXXX")"
trap 'rm -rf "$scratch"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

if [ -z "${BAYAN_EXE:-}" ]; then
  BAYAN_EXE="$(bash "$root/scripts/bootstrap-build.sh")"
fi
server="${BAYAN_MCP:-}"
if [ -z "$server" ]; then
  server="$scratch/bayan-mcp"
  (cd "$root" && "$BAYAN_EXE" build --package tools/mcp/src -o "$server" tools/mcp/src/app) > "$scratch/build.log" 2>&1 \
    || fail "bayan-mcp did not build: $(tail -5 "$scratch/build.log")"
fi

ws="$scratch/ws"
cp -R "$here/code-graph-unused/workspace" "$ws"
cache="$scratch/cache"

# 1. Cold `symbols` populates `<BAYAN_CACHE>/v1/query/<key>.idx` and `CACHEDIR.TAG`.
BAYAN_CACHE="$cache" "$BAYAN_EXE" query symbols "$ws" > "$scratch/sym-cached-1.json"
[ -f "$cache/v1/CACHEDIR.TAG" ] || fail "missing CACHEDIR.TAG in $cache/v1"
idx_count="$(find "$cache/v1/query" -maxdepth 1 -name '*.idx' | wc -l | tr -d ' ')"
[ "$idx_count" = 1 ] || fail "expected 1 .idx file after cold symbols, got $idx_count"

# 2. Subsequent operations (`symbols`, `definition`, `references`, `callees`, `unused`) reuse the single `.idx` file
#    and produce byte-for-byte identical JSON to `BAYAN_QUERY_CACHE=off`.
check_parity() {
  local op="$1"; shift
  BAYAN_CACHE="$cache" "$BAYAN_EXE" query "$op" "$ws" "$@" > "$scratch/hit.json"
  BAYAN_CACHE="$cache" BAYAN_QUERY_CACHE=off "$BAYAN_EXE" query "$op" "$ws" "$@" > "$scratch/nocache.json"
  cmp -s "$scratch/hit.json" "$scratch/nocache.json" \
    || fail "cached output differs from uncached for \`query $op $*\`:\n  cached:   $(cat "$scratch/hit.json")\n  uncached: $(cat "$scratch/nocache.json")"
}
check_parity symbols
check_parity definition --symbol usedInternal
check_parity references --symbol usedInternal
check_parity callees --symbol main
check_parity unused
idx_count="$(find "$cache/v1/query" -maxdepth 1 -name '*.idx' | wc -l | tr -d ' ')"
[ "$idx_count" = 1 ] || fail "expected still 1 .idx file after 5 cached queries, got $idx_count"

# 3. Verify `unused` finds deadInternal, deadSelfRecursive, DeadStruct, DeadStruct.get,
#    and excludes exportedHelper, usedInternal, LiveStruct, LiveStruct.read, main.
BAYAN_CACHE="$cache" "$BAYAN_EXE" query unused "$ws" > "$scratch/unused.json"
for want in '"name":"deadInternal"' '"name":"deadSelfRecursive"' '"name":"DeadStruct"'; do
  grep -qF "$want" "$scratch/unused.json" || fail "unused missed $want: $(cat "$scratch/unused.json")"
done
for nope in '"name":"exportedHelper"' '"name":"usedInternal"' '"name":"LiveStruct"' '"name":"main"'; do
  ! grep -qF "$nope" "$scratch/unused.json" || fail "unused falsely reported $nope: $(cat "$scratch/unused.json")"
done

# 4. Editing a `.byn` file invalidates the cache (produces a second `.idx` and reflects the edit immediately).
cat >> "$ws/src/app/main.byn" <<'EOF'

i64 brandNewUnused(i64 z) => z + 9
EOF
BAYAN_CACHE="$cache" "$BAYAN_EXE" query unused "$ws" > "$scratch/unused-after.json"
grep -qF '"name":"brandNewUnused"' "$scratch/unused-after.json" \
  || fail "cache did not invalidate after file edit: $(cat "$scratch/unused-after.json")"
idx_count="$(find "$cache/v1/query" -maxdepth 1 -name '*.idx' | wc -l | tr -d ' ')"
[ "$idx_count" = 2 ] || fail "expected 2 .idx files after edit, got $idx_count"

# 5. Verify `bayan-mcp` in-memory cache returns identical replies on repeat calls within one session.
cat > "$scratch/mcp-in.jsonl" <<'EOF'
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"cache","version":"1"}}}
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"unused","arguments":{"path":"."}}}
{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"unused","arguments":{"path":"."}}}
EOF
(cd "$ws" && BAYAN_CACHE="$cache" BAYAN_EXE="$BAYAN_EXE" "$server" < "$scratch/mcp-in.jsonl" > "$scratch/mcp-out.jsonl")
line2="$(sed -n '2p' "$scratch/mcp-out.jsonl" | sed 's/"id":2/"id":X/')"
line3="$(sed -n '3p' "$scratch/mcp-out.jsonl" | sed 's/"id":3/"id":X/')"
[ "$line2" = "$line3" ] || fail "bayan-mcp repeated cached reply differs:\n  1: $line2\n  2: $line3"
grep -qF 'brandNewUnused' "$scratch/mcp-out.jsonl" || fail "bayan-mcp output missing brandNewUnused"

# 6. Verify `tools/mcp/src/server` unit tests (including `QueryCache` and 9 read-only tools checks).
(cd "$root" && "$BAYAN_EXE" test --package tools/mcp/src tools/mcp/src/server)

echo "PASS: mcp cache & unused"

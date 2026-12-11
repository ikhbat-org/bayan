#!/usr/bin/env bash
# Tests tests/tooling/mcp/replay.sh against a stub server, so no compiler is built: BAYAN_UPDATE=1 writes out.jsonl from the server's
# stdout with the workspace path (as copied and as resolved) replaced by <root> and the duration that ends a `bayan test` summary,
# and no other, by Ts; the server runs in a fresh copy of workspace/ (a link kept) with the flags in args and the stdin in.jsonl
# gives, @long N and @crlf TEXT expanded; a replay then passes; an edited out.jsonl fails naming the session and its first differing
# line; a server exiting non-zero fails; an unknown session exits 2.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
replay="$root/tests/tooling/mcp/replay.sh"
# under $BAYAN_SCRATCH_DIR/bayan-scratch when set and absolute (the 020 recorder's scratch, so its link poisons no checkout directory; spec 020 T13a)
case "${BAYAN_SCRATCH_DIR:-}" in /*) base="$BAYAN_SCRATCH_DIR/bayan-scratch" ;; *) base="$root/tmp" ;; esac
mkdir -p "$base"; tmp="$(mktemp -d "$base/mcp-replay-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
case "${BAYAN_SCRATCH_DIR:-}" in /*) case "$tmp" in "$BAYAN_SCRATCH_DIR/bayan-scratch/"*) ;; *) fail "work dir $tmp is not under \$BAYAN_SCRATCH_DIR/bayan-scratch" ;; esac ;; *) case "$tmp" in "$root/tmp/"*) ;; *) fail "work dir $tmp is not under the checkout's tmp" ;; esac ;; esac

# The stub prints its working directory and flags, then each line (its length when it is long), and ` cr` after it when it ended in
# CR; a line `exit N` makes it exit N.
cat > "$tmp/stub" <<'EOF'
#!/usr/bin/env bash
printf '{"cwd":"%s","real":"%s","args":"%s","link":"%s","exe":"%s"}\n' "$PWD" "$(pwd -P)" "$*" "$(cat link 2>/dev/null)" "${BAYAN_EXE-unset}"
[ -z "${BAYAN_EXE+x}" ] && printf '{"bayan":"%s"}\n' "$(readlink "$(command -v bayan)")"
while IFS= read -r l; do
  case "$l" in (exit\ *) exit "${l#exit }" ;; esac
  cr=; case "$l" in (*$'\r') cr=cr; l="${l%$'\r'}" ;; esac
  if [ ${#l} -gt 100 ]; then printf "%s%s\n" "${#l}" "${cr:+ $cr}"; else printf "%s%s\n" "$l" "${cr:+ $cr}"; fi
done
EOF
chmod +x "$tmp/stub"
export BAYAN_MCP="$tmp/stub" BAYAN_EXE=/bin/false

s="$tmp/sessions/one"
mkdir -p "$s/workspace" "$tmp/outside"
echo linked > "$tmp/outside/f"; ln -s "$tmp/outside/f" "$s/workspace/link"
printf -- '--allow-write\n--root\n.\n' > "$s/args"
# Then `bayan test` summaries as the text item (`\\n`) and structuredContent (`\n`) hold them, whose duration becomes Ts, and
# durations elsewhere, which stay.
printf '%s\n' '{"a":1}' '@long 2000' '@crlf {"b":2}' '"a\\n◆ 1 passed · 0.41s\\n"' '"◆ 0 passed · ✗ 1 failed · 0 pending · 12.07s\n"' \
  '"took 1.25s\n◆ 1 passed"' '"x · 2.50s\n"' > "$s/in.jsonl"

BAYAN_UPDATE=1 bash "$replay" "$s" 2> "$tmp/log" || fail "BAYAN_UPDATE=1 failed: $(cat "$tmp/log")"
want='{"cwd":"<root>","real":"<root>","args":"--allow-write --root .","link":"linked","exe":"/bin/false"}
{"a":1}
2000
{"b":2} cr
"a\\n◆ 1 passed · Ts\\n"
"◆ 0 passed · ✗ 1 failed · 0 pending · Ts\n"
"took 1.25s\n◆ 1 passed"
"x · 2.50s\n"'
[ "$(cat "$s/out.jsonl")" = "$want" ] || fail "out.jsonl is not as expected: $(cat "$s/out.jsonl")"
bash "$replay" "$s" 2> "$tmp/log" || fail "a replay of the written session failed: $(cat "$tmp/log")"
grep -q 'sessions passed' "$tmp/log" || fail "a passing replay did not say so: $(cat "$tmp/log")"
[ "$(cat "$s/workspace/link")" = linked ] && [ -L "$s/workspace/link" ] || fail "the session's own workspace was changed"

# --driver: the same session through `$BAYAN_EXE mcp <flags>`, the server named by BAYAN_MCP; a stub driver that is not called with
# `mcp` first exits 9, so the replay fails.
printf '%s\n' '#!/usr/bin/env bash' '[ "${1:-}" = mcp ] || exit 9' 'shift; BAYAN_EXE=/bin/false exec "$BAYAN_MCP" "$@"' > "$tmp/driver"
chmod +x "$tmp/driver"
BAYAN_EXE="$tmp/driver" bash "$replay" --driver "$s" 2> "$tmp/log" || fail "a --driver replay failed: $(cat "$tmp/log")"
grep -q 'sessions passed through bayan mcp' "$tmp/log" || fail "a --driver replay did not say so: $(cat "$tmp/log")"
if BAYAN_EXE="$tmp/stub" bash "$replay" --driver "$s" 2> "$tmp/log"; then fail "--driver ran the server, not the driver"; fi
# A shim that replies but does not exit when its stdin closes is killed and fails the live check; one exiting 4 fails it too.
printf '%s\n' '#!/usr/bin/env bash' 'IFS= read -r l; printf "{}\n"; [ -p /dev/stdin ] && exec sleep 60; exit 0' > "$tmp/stuck"
chmod +x "$tmp/stuck"
start=$SECONDS
if BAYAN_EXE="$tmp/stuck" bash "$replay" --driver "$s" 2> "$tmp/log"; then fail "a shim that never exits passed --driver"; fi
grep -q 'did not exit within 10 s of its stdin closing' "$tmp/log" || fail "a shim that never exits was not reported: $(cat "$tmp/log")"
[ $((SECONDS - start)) -lt 40 ] || fail "a shim that never exits held the replay $((SECONDS - start)) s"
printf '%s\n' '#!/usr/bin/env bash' 'IFS= read -r l; printf "{}\n"; cat > /dev/null; exit 4' > "$tmp/exit4"
chmod +x "$tmp/exit4"
if BAYAN_EXE="$tmp/exit4" bash "$replay" --driver "$s" 2> "$tmp/log"; then fail "a shim exiting 4 passed --driver"; fi
grep -q 'bayan mcp exited 4 after its stdin closed' "$tmp/log" || fail "a shim exiting 4 was not reported: $(cat "$tmp/log")"

# bayan-on-path: BAYAN_EXE unset, and `bayan` on PATH a link to it.
p="$tmp/sessions/path"; mkdir -p "$p"; : > "$p/bayan-on-path"; printf '{}\n' > "$p/in.jsonl"
# The link needs a target that exists: macOS has no /bin/false.
f=/bin/false; [ -x "$f" ] || f=/usr/bin/false
BAYAN_EXE="$f" BAYAN_UPDATE=1 bash "$replay" "$p" 2> "$tmp/log" || fail "a bayan-on-path session failed: $(cat "$tmp/log")"
[ "$(sed -n 's/.*"exe":"\([^"]*\)".*/\1/p;2p' "$p/out.jsonl")" = "unset
{\"bayan\":\"$f\"}" ] || fail "bayan-on-path did not unset BAYAN_EXE and link bayan to it: $(cat "$p/out.jsonl")"

sed -i.bak '3s/2000/1999/' "$s/out.jsonl"
if bash "$replay" "$s" 2> "$tmp/log"; then fail "an edited out.jsonl passed"; fi
grep -q 'one: differs at line 3' "$tmp/log" || fail "the mismatch did not name the session and line 3: $(cat "$tmp/log")"
grep -q 'expected: 1999' "$tmp/log" && grep -q 'got:      2000' "$tmp/log" || fail "the mismatch did not show both lines: $(cat "$tmp/log")"

printf '%s\n' '{}' 'exit 3' > "$s/in.jsonl"
if bash "$replay" "$s" 2> "$tmp/log"; then fail "a server exiting 3 passed"; fi
grep -q 'one: the server exited 3' "$tmp/log" || fail "a server exiting 3 was not reported: $(cat "$tmp/log")"

set +e; bash "$replay" "$tmp/sessions/none" 2> /dev/null; code=$?; set -e
[ $code = 2 ] || fail "an unknown session exited $code, not 2"
echo "replay.test.sh: ok"

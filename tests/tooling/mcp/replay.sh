#!/usr/bin/env bash
# Replays the bayan-mcp transcript sessions (plan 021 T4) against the server, or rewrites their expected output.
#   replay.sh [--driver] [session...]
#                            a session is a name under this directory or a path to a session directory; none means every
#                            directory here that holds an in.jsonl. --driver runs each session through `$BAYAN_EXE mcp` (the
#                            driver shim) with BAYAN_MCP set to the server, instead of the server itself; first it checks that
#                            the shim relays a reply while the client's stdin is still open (one `server/discover` written to a
#                            FIFO held open; the first stdout line must come within 20 s), which a transcript cannot show.
# A session directory holds:
#   workspace/  copied (links kept) to a fresh directory under the repo tmp/, whose resolved path is always 400 bytes (padded),
#               which is the server's working directory and so its root (optional);
#   args        the server's flags, one per line, such as --allow-write (optional);
#   bayan-on-path  present: the server runs with BAYAN_EXE unset and a directory holding `bayan` (a link to $BAYAN_EXE) first on
#               PATH, so it finds its child the other way (optional);
#   in.jsonl    the server's stdin, line by line as written, with two directives so the file stays small and LF-only:
#                 @long N      a line of N bytes of `x`;
#                 @crlf TEXT   TEXT ended with CR LF instead of LF;
#   out.jsonl   the server's stdout, with the workspace path (as copied and as resolved) replaced by <root> and a
#               `bayan test` duration (the ` 0.41s` that ends its `◆ … · ` summary line, and no other) by ` Ts`.
# A session whose output differs from out.jsonl, or whose server exits non-zero, fails: its name and the first differing line are
# printed. BAYAN_UPDATE=1 rewrites out.jsonl instead. Exit 0 when every session passed, 1 on a failure, 2 on a usage or build error.
# BAYAN_MCP  the server executable; unset, it is built from tools/mcp/src with BAYAN_EXE into this run's
#            scratch directory (mktemp -d under tmp/, removed when the run ends).
# BAYAN_EXE  the self-hosted compiler, also the `bayan` the server runs; unset, scripts/bootstrap-build.sh builds it.
set -uo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"

driver=0 via=
if [ "${1:-}" = --driver ]; then driver=1 via=" through bayan mcp"; shift; fi
sessions=()
if [ $# -eq 0 ]; then
  for d in "$here"/*/; do [ -f "$d/in.jsonl" ] && sessions+=("${d%/}"); done
else
  for s in "$@"; do
    case "$s" in */*) d="$s" ;; *) d="$here/$s" ;; esac
    [ -f "$d/in.jsonl" ] || { echo "replay: no session at $d" >&2; exit 2; }
    sessions+=("$(cd "$d" && pwd)")
  done
fi
[ ${#sessions[@]} -gt 0 ] || { echo "replay: no sessions" >&2; exit 2; }

mkdir -p "$root/tmp"
scratch="$(mktemp -d "$root/tmp/mcp-replay.XXXXXX")"
trap 'chmod -R u+rwX "$scratch" 2>/dev/null; rm -rf "$scratch"' EXIT
scratchReal="$(cd "$scratch" && pwd -P)" wslen=400

if [ -z "${BAYAN_EXE:-}" ]; then
  BAYAN_EXE="$(bash "$root/scripts/bootstrap-build.sh")" || { echo "replay: bootstrap build failed" >&2; exit 2; }
fi
export BAYAN_EXE
server="${BAYAN_MCP:-}"
if [ -z "$server" ]; then
  build="$scratch/.build"
  mkdir "$build"
  (cd "$root" && "$BAYAN_EXE" build --package tools/mcp/src -o "$build/bayan-mcp" tools/mcp/src/app) > "$build/build.log" 2>&1 \
    || { echo "replay: build failed: $(tail -5 "$build/build.log")" >&2; exit 2; }
  server="$build/bayan-mcp"
fi
[ -x "$server" ] || { echo "replay: $server is not executable" >&2; exit 2; }

# The extended regular expression that matches $1 literally, for sed -E.
literal() { printf '%s' "$1" | sed -e 's/[]\/$*.^|[+?(){}]/\\&/g'; }

failed=0
if [ $driver = 1 ]; then
  live="$scratch/.live"
  mkdir "$live" && mkfifo "$live/in" || { echo "replay: cannot make $live/in" >&2; exit 2; }
  (cd "$live" && BAYAN_MCP="$server" exec "$BAYAN_EXE" mcp < in > out 2> err) &
  pid=$!
  exec 3> "$live/in"
  # A shim gone before the write leaves no reader: the write then fails (EPIPE) instead of killing this script (SIGPIPE).
  trap '' PIPE
  printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"server/discover","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}}' >&3 2> /dev/null || true
  trap - PIPE
  i=0
  while [ ! -s "$live/out" ] && [ $i -lt 200 ]; do sleep 0.1; i=$((i + 1)); done
  got="$(head -n 1 "$live/out")"
  exec 3>&-
  # The shim must exit once its stdin closes; one still running after 10 s is killed and fails the check.
  i=0
  while kill -0 $pid 2> /dev/null && [ $i -lt 100 ]; do sleep 0.1; i=$((i + 1)); done
  if kill -0 $pid 2> /dev/null; then
    kill $pid 2> /dev/null || true
    echo "replay: --driver: bayan mcp did not exit within 10 s of its stdin closing" >&2
    failed=1
    wait $pid 2> /dev/null || true
  else
    code=0; wait $pid || code=$?
    if [ $code != 0 ]; then echo "replay: --driver: bayan mcp exited $code after its stdin closed: $(head -c 300 "$live/err")" >&2; failed=1; fi
  fi
  if [ -z "$got" ]; then
    echo "replay: --driver: no reply within 20 s while stdin was open: $(head -c 300 "$live/err")" >&2
    failed=1
  fi
fi
for s in "${sessions[@]}"; do
  name="$(basename "$s")"
  dir="$scratch/$name"
  mkdir -p "$dir"
  # The workspace's resolved path is always $wslen bytes, padded with `_` directories, so the output's bytes before <root> replaces
  # it do not depend on where the checkout is: Io.run's 64 KiB capture cuts check-truncated's diagnostics at the same line anywhere.
  rem=$((wslen - ${#scratchReal} - ${#name} - 4)) pad=
  [ $rem -ge 2 ] || { echo "replay: $scratchReal is too long for a $wslen-byte workspace path" >&2; exit 2; }
  while [ $rem -gt 102 ]; do pad="$pad/$(printf '%100s' '' | tr ' ' _)"; rem=$((rem - 101)); done
  pad="$pad/$(printf "%$((rem - 1))s" '' | tr ' ' _)"
  ws="$dir$pad/ws"
  mkdir -p "$dir$pad"
  if [ -d "$s/workspace" ]; then cp -R "$s/workspace" "$ws"; else mkdir "$ws"; fi
  real="$(cd "$ws" && pwd -P)"
  [ ${#real} = $wslen ] || { echo "replay: $name: the workspace path is ${#real} bytes, not $wslen: $real" >&2; exit 2; }
  : > "$dir/in"
  while IFS= read -r line || [ -n "$line" ]; do
    case "$line" in
      (@long\ *) n="${line#@long }"; head -c "$n" < /dev/zero | tr '\0' x >> "$dir/in"; printf '\n' >> "$dir/in" ;;
      (@crlf\ *) printf '%s\r\n' "${line#@crlf }" >> "$dir/in" ;;
      (*) printf '%s\n' "$line" >> "$dir/in" ;;
    esac
  done < "$s/in.jsonl"
  flags=()
  if [ -f "$s/args" ]; then
    while IFS= read -r a || [ -n "$a" ]; do [ -n "$a" ] && flags+=("$a"); done < "$s/args"
  fi
  envs=()
  if [ -f "$s/bayan-on-path" ]; then
    mkdir "$dir/bin" && ln -s "$BAYAN_EXE" "$dir/bin/bayan"
    envs=(-u BAYAN_EXE "PATH=$dir/bin:$PATH")
  fi
  if [ $driver = 1 ]; then
    (cd "$ws" && env ${envs[@]+"${envs[@]}"} BAYAN_MCP="$server" "$BAYAN_EXE" mcp ${flags[@]+"${flags[@]}"} < "$dir/in" > "$dir/raw" 2> "$dir/stderr"); code=$?
  else
    (cd "$ws" && env ${envs[@]+"${envs[@]}"} "$server" ${flags[@]+"${flags[@]}"} < "$dir/in" > "$dir/raw" 2> "$dir/stderr"); code=$?
  fi
  # The duration is the ` N.NNs` that ends a `◆ … · ` summary line of `bayan test`: in the JSON text the line starts after `"` or an
  # escaped newline and ends before an escaped character or `"`.
  LC_ALL=C sed -E -e "s|$(literal "$real")|<root>|g" -e "s|$(literal "$ws")|<root>|g" \
      -e 's/((\\+n|")◆ [^\\"]*· )[0-9]+\.[0-9][0-9]s([\\"])/\1Ts\3/g' "$dir/raw" > "$dir/out"
  if [ $code -ne 0 ]; then
    echo "replay: $name: the server exited $code: $(head -c 300 "$dir/stderr")" >&2
    failed=1; continue
  fi
  if [ "${BAYAN_UPDATE:-}" = 1 ]; then
    cp "$dir/out" "$s/out.jsonl"
    echo "replay: $name: $(wc -l < "$s/out.jsonl" | tr -d ' ') lines written" >&2
  elif cmp -s "$dir/out" "$s/out.jsonl"; then
    :
  else
    n="$(cmp "$dir/out" "$s/out.jsonl" 2>/dev/null | sed -n 's/.* line \([0-9][0-9]*\).*/\1/p')"
    [ -n "$n" ] || n=$(( $(wc -l < "$dir/out") < $(wc -l < "$s/out.jsonl" 2>/dev/null || echo 0) ? $(wc -l < "$dir/out") + 1 : $(wc -l < "$s/out.jsonl" 2>/dev/null || echo 0) + 1 ))
    echo "replay: $name: differs at line $n" >&2
    echo "  expected: $(sed -n "${n}p" "$s/out.jsonl" 2>/dev/null | cut -c1-300)" >&2
    echo "  got:      $(sed -n "${n}p" "$dir/out" | cut -c1-300)" >&2
    failed=1
  fi
done
[ $failed = 0 ] && echo "replay: ${#sessions[@]} sessions passed$via" >&2
exit $failed

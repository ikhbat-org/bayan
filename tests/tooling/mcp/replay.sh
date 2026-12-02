#!/usr/bin/env bash
# Replays the bayan-mcp transcript sessions (plan 021 T4) against the server, or rewrites their expected output.
#   replay.sh [session...]   a session is a name under this directory or a path to a session directory; none means every
#                            directory here that holds an in.jsonl.
# A session directory holds:
#   workspace/  copied (links kept) to a fresh directory under the repo tmp/, whose resolved path is always 400 bytes (padded),
#               which is the server's working directory and so its root (optional);
#   args        the server's flags, one per line, such as --allow-write (optional);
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
  (cd "$ws" && "$server" ${flags[@]+"${flags[@]}"} < "$dir/in" > "$dir/raw" 2> "$dir/stderr"); code=$?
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
[ $failed = 0 ] && echo "replay: ${#sessions[@]} sessions passed" >&2
exit $failed

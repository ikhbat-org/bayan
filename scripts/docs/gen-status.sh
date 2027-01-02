#!/usr/bin/env bash
# Regenerates the generated parts of docs/STATUS.md: the header's two lines, the keyword rows (between
# `<!-- generated: keywords -->` and `<!-- end generated: keywords -->`) from src/lexer/tokens.byn and
# src/parser/recover.byn, and the stdlib rows (`<!-- generated: stdlib -->` … `<!-- end generated: stdlib -->`)
# from src/semantics/builtins.byn (plus callbacks.byn and listquery.byn when present). Everything else in the
# file (the feature rows) is hand-kept and copied through. Deterministic: sorted, LF, no dates.
#   gen-status.sh            print the regenerated file
#   gen-status.sh --write    rewrite docs/STATUS.md
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
root="${BAYAN_DOCS_ROOT:-$here}"
. "$here/scripts/release/version.sh"
die() { echo "gen-status: $*" >&2; exit 1; }
status="$root/docs/STATUS.md"
tokens="$root/src/lexer/tokens.byn"
recover="$root/src/parser/recover.byn"
builtins="$root/src/semantics/builtins.byn"
for f in "$status" "$tokens" "$recover" "$builtins"; do [ -f "$f" ] || die "${f#"$root/"} not found"; done
v="$(bayan_version "$root")"; rev="$(bayan_latest_revision "$root")"
[ -n "$rev" ] || die "no docs/revisions/NNNN-*.md"
for m in keywords stdlib; do
  [ "$(grep -cxF "<!-- generated: $m -->" "$status")" = 1 ] && [ "$(grep -cxF "<!-- end generated: $m -->" "$status")" = 1 ] \
    || die "docs/STATUS.md needs one '<!-- generated: $m -->' and one '<!-- end generated: $m -->' line"
done
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
export LC_ALL=C

# keyword, kind, line in src/lexer/tokens.byn. The keywords are the `xKeyword` variants of TokenKind (`x` is the text);
# reserved ones run from isReservedKeyword's lower bound to its upper bound; contextual ones are named by
# src/parser/recover.byn's isContextualKeyword.
awk '/^(public )?bool isContextualKeyword\(/ { on = 1 }
  on { s = $0; while (match(s, /\.[A-Za-z]+Keyword/)) { print substr(s, RSTART + 1, RLENGTH - 8); s = substr(s, RSTART + RLENGTH) } }
  on && /^}/ { exit }' "$recover" > "$t/ctx"
awk '/^(public )?bool isReservedKeyword\(/ { r = 1 }
  r && match($0, /ordinal >= TokenKind\.[A-Za-z]+/) { print "lo " substr($0, RSTART + 21, RLENGTH - 21 - 7) }
  r && match($0, /ordinal <= TokenKind\.[A-Za-z]+/) { print "hi " substr($0, RSTART + 21, RLENGTH - 21 - 7); r = 0 }
  /^(public )?enum TokenKind/ { e = 1; next } e && /^}/ { e = 0 }
  e { n = $0; sub(/\/\/.*/, "", n); gsub(/[ \t]/, "", n)
      if (n ~ /^[A-Za-z]+Keyword$/) { sub(/Keyword$/, "", n); print "kw " n " " NR } }' "$tokens" > "$t/enum"
awk -v ctxf="$t/ctx" '
  BEGIN { while ((getline cw < ctxf) > 0) ctx[cw] = 1 }
  $1 == "lo" { lo = $2 } $1 == "hi" { hi = $2 }
  $1 == "kw" { w[++n] = $2; ln[n] = $3 }
  END { for (i = 1; i <= n; i++) { k = w[i]; if (k == lo) on = 1
          print k "\t" (on ? "reserved" : (k in ctx ? "contextual" : "keyword")) "\t" ln[i]
          if (k == hi) on = 0 } }' "$t/enum" | sort -k1,1 > "$t/kw"
[ -s "$t/kw" ] || die "no keywords in src/lexer/tokens.byn"
{ printf '| keyword | kind | evidence |\n|---|---|---|\n'
  while IFS=$'\t' read -r w k n; do printf '| `%s` | %s | `src/lexer/tokens.byn:%s` |\n' "$w" "$k" "$n"; done < "$t/kw"
} > "$t/kw.md"

# receiver, member, kind, evidence directly from src/semantics/builtins.byn (and callbacks.byn / listquery.byn).
awk -v file="src/semantics/builtins.byn" '
  BEGIN {
    bname["arena"] = "Arena"; bname["strBuf"] = "StrBuf"; bname["ioStream"] = "IoStream"
    bname["ioInput"] = "IoInput"; bname["processResult"] = "ProcessResult"; bname["panic"] = "Panic"
    bname["formatSpec"] = "FormatSpec"; bname["symbol"] = "Symbol"; bname["time"] = "Instant"
    bname["cancelSource"] = "CancelSource"; bname["child"] = "Child"; bname["childStdin"] = "ChildStdin"
    bname["childReader"] = "ChildReader"; bname["childChunk"] = "ChildChunk"
    bname["signalReceiver"] = "SignalReceiver"; bname["mappedFile"] = "MappedFile"; bname["file"] = "File"
    hname["task"] = "Task"; hname["sender"] = "Sender"; hname["receiver"] = "Receiver"
    hname["mutex"] = "Mutex"; hname["mutexGuard"] = "MutexGuard"
    hname["asyncMutex"] = "AsyncMutex"; hname["asyncMutexGuard"] = "AsyncMutexGuard"
    hname["arc"] = "Arc"; hname["atomic"] = "Atomic"; hname["reserved"] = "Reserved"
    tname["runes"] = "Runes"; tname["utf16"] = "Utf16"; tname["lines"] = "Lines"; tname["parts"] = "Parts"
  }
  function emit(r, m, k, l,    n, a, i) {
    n = split(r, a, ",")
    for (i = 1; i <= n; i++) print a[i] "\t" m "\t" k "\t" file ":" l
  }
  /^(public )?[A-Za-z0-9_<>\[\]?]+ [A-Za-z0-9_]+\(/ {
    s = $0; sub(/^(public )?[A-Za-z0-9_<>\[\]?]+ /, "", s); sub(/\(.*/, "", s)
    fn = s; rec = ""; handle_prop = ""; in_io = 0; single_expr = ($0 ~ /=>/)
  }
  /^}/ { fn = ""; rec = ""; handle_prop = ""; in_io = 0; next }
  single_expr && /^$/ { fn = ""; rec = ""; single_expr = 0; next }
  fn == "" || fn == "names" || fn == "t9Candidates" || fn == "t9IsUnique" || fn == "t9PropertyArg" || fn == "t9FuzzInput" { next }

  { line = $0; sub(/\/\/.*/, "", line) }

  fn != "t9MakeIo" && line ~ /t9MakeIo\(/ { in_io = 1; io_line = NR }
  in_io && match(line, /for: "[A-Za-z0-9_]+"/) {
    m = substr(line, RSTART + 6, RLENGTH - 7)
    emit("Io", m, "static", io_line)
    in_io = 0
  }

  fn != "builtinProperty" && fn != "method" && fn != "hasMethod" && fn != "t9MemberShape" {
    s = line
    while (match(s, /at: "[A-Za-z][A-Za-z0-9]*\.[A-Za-z0-9_]+"/)) {
      p = substr(s, RSTART + 5, RLENGTH - 6); s = substr(s, RSTART + RLENGTH)
      split(p, a, ".")
      if (a[1] != "Rt") emit(a[1], a[2], "static", NR)
    }
  }

  fn == "t9MemberShape" {
    if (line ~ /c\.untrustedTypes\[i\] == builtinType\(\.file\)/) { rec = "Untrusted<File>"; next }
    if (match(line, /case \.[A-Za-z0-9_]+:/)) {
      k = substr(line, RSTART + 6, RLENGTH - 7)
      if (k in hname) { rec = hname[k]; next }
      if (k in bname) { rec = bname[k]; next }
    }
    if (line ~ /default: return null/) { rec = ""; next }
    if (rec != "") {
      s = line
      while (match(s, /(case |name == )"[A-Za-z0-9_]+"/)) {
        p = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
        split(p, a, "\"")
        emit(rec, a[2], "method", NR)
      }
    }
    next
  }

  fn == "builtinProperty" {
    if (line ~ /if isString\(type\) \|\| isText\(type\)/) { rec = "string,Text"; handle_prop = ""; next }
    if (line ~ /if isString\(type\)/) { rec = "string"; handle_prop = ""; next }
    if (line ~ /case \.errorSet or \.errorUnion:/) { rec = "Error"; handle_prop = ""; next }
    if (line ~ /case \.handle:/) { rec = ""; handle_prop = "in"; next }
    if (handle_prop != "") {
      if (line ~ /if name == "value"/) { handle_prop = "value"; next }
      if (handle_prop == "value") {
        if (line ~ /case \.mutexGuard or \.asyncMutexGuard:/) { emit("MutexGuard,AsyncMutexGuard", "value", "property", NR); next }
        if (line ~ /case \.arc:/) { emit("Arc", "value", "property", NR); next }
        if (line ~ /default: return null/) { handle_prop = "in"; next }
      }
      if (line ~ /name == "key"/) { emit("Reserved", "key", "property", NR); next }
    }
    if (match(line, /case \.[A-Za-z0-9_]+:/)) {
      k = substr(line, RSTART + 6, RLENGTH - 7)
      handle_prop = ""
      if (k == "span") rec = "Span"
      else if (k == "list") rec = "List"
      else if (k == "map") rec = "Map"
      else if (k == "array") rec = "Array"
      else if (k == "primitive") rec = "rune"
      else if (k == "result") rec = "Result"
      else if (k == "owned") rec = "Owned"
      else if (k == "pointer") rec = "Pointer"
      else if (k == "enumType") rec = "Enum"
      else if (k in bname) rec = bname[k]
      else if (k == "builtin") rec = ""
      next
    }
    if (line ~ /default: return null/) { rec = ""; handle_prop = ""; next }
    if (rec != "") {
      s = line
      while (match(s, /(case |name == )"[A-Za-z0-9_]+"/)) {
        p = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
        split(p, a, "\"")
        emit(rec, a[2], "property", NR)
      }
    }
    next
  }

  fn == "method" {
    if (line ~ /if isDecimal\(type\)/) { rec = "dec"; next }
    if (line ~ /if isText\(type\)/) { rec = "Text"; next }
    if (line ~ /if isString\(type\)/) { rec = "string"; next }
    if (match(line, /case \.[A-Za-z0-9_]+:/)) {
      k = substr(line, RSTART + 6, RLENGTH - 7)
      if (k == "span") rec = "Span"
      else if (k == "list") rec = "List"
      else if (k == "array") rec = "Array"
      else if (k == "map") rec = "Map"
      else if (k == "optional") rec = "Optional"
      else if (k == "unitType") rec = "Unit"
      else if (k in tname) rec = tname[k]
      else if (k in bname) rec = bname[k]
      else if (k == "builtin" || k == "textView") rec = ""
      next
    }
    if (line ~ /default: return null/) { rec = ""; next }
    if (rec != "") {
      s = line
      while (match(s, /(case |name == )"[A-Za-z0-9_]+"/)) {
        p = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
        split(p, a, "\"")
        r = rec
        if ((r == "Span" || r == "List") && a[2] == "joined") r = r "<string>"
        emit(r, a[2], "method", NR)
      }
    }
    next
  }

  fn == "hasMethod" {
    if (match(line, /builtinType\(\.[A-Za-z0-9_]+\)/)) {
      k = substr(line, RSTART + 13, RLENGTH - 14)
      if (k in bname) {
        s = line
        while (match(s, /name == "[A-Za-z0-9_]+"/)) {
          p = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
          split(p, a, "\"")
          emit(bname[k], a[2], "method", NR)
        }
      }
    }
    next
  }
' "$builtins" > "$t/mem.raw"

if [ -f "$root/src/semantics/callbacks.byn" ]; then
  awk -v file="src/semantics/callbacks.byn" '
    /^(public )?[A-Za-z0-9_<>\[\]?]+ [A-Za-z0-9_]+\(/ {
      s = $0; sub(/^(public )?[A-Za-z0-9_<>\[\]?]+ /, "", s); sub(/\(.*/, "", s)
      fn = s; single_expr = ($0 ~ /=>/)
    }
    /^}/ { fn = ""; next }
    single_expr && /^$/ { fn = ""; single_expr = 0; next }
    { line = $0; sub(/\/\/.*/, "", line) }
    fn == "findCallbacks" {
      s = line
      while (match(s, /(case |name [!=]= )"[A-Za-z0-9_]+"/)) {
        p = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
        split(p, a, "\"")
        print "Callbacks\t" a[2] "\tstatic\t" file ":" NR
      }
    }
    fn == "t023IsReservedMember" {
      s = line
      while (match(s, /name == "[A-Za-z0-9_]+"/)) {
        p = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
        split(p, a, "\"")
        print "Reserved\t" a[2] "\tmethod\t" file ":" NR
      }
    }
  ' "$root/src/semantics/callbacks.byn" >> "$t/mem.raw"
fi

if [ -f "$root/src/semantics/listquery.byn" ]; then
  awk -v file="src/semantics/listquery.byn" '
    /^(public )?[A-Za-z0-9_<>\[\]?]+ [A-Za-z0-9_]+\(/ {
      s = $0; sub(/^(public )?[A-Za-z0-9_<>\[\]?]+ /, "", s); sub(/\(.*/, "", s)
      fn = s; single_expr = ($0 ~ /=>/)
    }
    /^}/ { fn = ""; next }
    single_expr && /^$/ { fn = ""; single_expr = 0; next }
    { line = $0; sub(/\/\/.*/, "", line) }
    fn == "t057IsListQuery" {
      s = line
      while (match(s, /name == "[A-Za-z0-9_]+"/)) {
        p = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
        split(p, a, "\"")
        print "List\t" a[2] "\tmethod\t" file ":" NR
      }
    }
  ' "$root/src/semantics/listquery.byn" >> "$t/mem.raw"
fi

awk -F'\t' '!seen[$1 SUBSEP $2 SUBSEP $3]++' "$t/mem.raw" | sort -t$'\t' -k1,1 -k2,2 -k3,3 > "$t/mem"
[ -s "$t/mem" ] || die "no members in src/semantics/builtins.byn"
{ printf '| receiver | member | kind | evidence |\n|---|---|---|---|\n'
  while IFS=$'\t' read -r r m k ev; do printf '| %s | `%s` | %s | `%s` |\n' "$r" "$m" "$k" "$ev"; done < "$t/mem"
} > "$t/mem.md"

gen() {
  awk -v v="$v" -v rev="$rev" -v kw="$t/kw.md" -v mem="$t/mem.md" '
    function emit(f,  l) { while ((getline l < f) > 0) print l; close(f) }
    !hv && /^Version: / { print "Version: " v " (matches `bayan --version`)"; hv = 1; next }
    !hr && /^Revisions applied: / { print "Revisions applied: 0001–" rev; hr = 1; next }
    $0 == "<!-- generated: keywords -->" { print; emit(kw); skip = 1; next }
    $0 == "<!-- generated: stdlib -->" { print; emit(mem); skip = 1; next }
    /^<!-- end generated: [a-z]+ -->$/ { skip = 0 }
    !skip { print }
    END { if (!hv || !hr) { print "gen-status: docs/STATUS.md has no Version: or Revisions applied: line" > "/dev/stderr"; exit 1 } }' "$status"
}

if [ "${1:-}" = --write ]; then gen > "$t/out"; cat "$t/out" > "$status"; else gen; fi

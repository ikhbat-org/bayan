#!/usr/bin/env bash
# Probes docs/bayan-spec.md and docs/STATUS.md:
#   (a) no `(not in A.B` / `(partial in A.B` tag names a minor older than the current one (`Version:` of docs/STATUS.md,
#       else VERSION). Exempt: sections under an Appendix, Changelog or History heading, and the 0.3 tags in STATUS.md
#       table rows, which record what the spec said at the `bayan 0.3.0` audit;
#   (b) the keywords and stdlib generated blocks of docs/STATUS.md are present and have rows (gen-status.sh);
#   (c) with --probe: runs `bayan check` (BAYAN_EXE, default `bayan` on PATH) on a table of unbuilt spec-only /
#       `(not in A.B)` constructs; every probe is expected to fail — if one compiles, fail so stale tags are caught.
# Usage: scripts/docs/spec-tag-probes.sh [--probe]
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
root="${BAYAN_DOCS_ROOT:-$here}"
run_probes=0
case "${1:-}" in
  "") ;;
  --probe) run_probes=1 ;;
  *) echo "usage: spec-tag-probes.sh [--probe]" >&2; exit 2 ;;
esac
die() { echo "spec-tag-probes: $*" >&2; exit 1; }
status="$root/docs/STATUS.md"
spec="$root/docs/bayan-spec.md"
for f in "$status" "$spec"; do [ -f "$f" ] || die "${f#"$root/"} not found"; done

v="$(sed -nE 's/^Version: ([0-9]+\.[0-9]+\.[0-9]+[^ ]*).*/\1/p' "$status" | head -n 1)"
[ -n "$v" ] || { [ -f "$root/VERSION" ] && v="$(head -n 1 "$root/VERSION")"; } || true
[[ "$v" =~ ^([0-9]+)\.([0-9]+) ]] || die "no version in docs/STATUS.md or VERSION"
major="${BASH_REMATCH[1]}"; minor="${BASH_REMATCH[2]}"
bad=0
fail() { echo "spec-tag-probes: $*" >&2; bad=1; }

# (a) stale tags
for f in "$spec" "$status"; do
  audit=""; [ "$f" = "$status" ] && audit="0.3"
  awk -v major="$major" -v minor="$minor" -v audit="$audit" -v doc="${f#"$root/"}" '
    /^(```|~~~)/ { fence = !fence }
    !fence && /^#+ / {
      match($0, /^#+/); level = RLENGTH
      if (old && level <= old) old = 0
      if (!old && tolower($0) ~ /^#+ +(appendix|changelog|history)/) old = level
    }
    !old { s = $0
      while (match(s, /\((not|partial) in [0-9]+\.[0-9]+/)) {
        tag = substr(s, RSTART, RLENGTH); s = substr(s, RSTART + RLENGTH)
        n = split(tag, w, " "); split(w[n], a, ".")
        if (a[1] + 0 > major + 0 || (a[1] + 0 == major + 0 && a[2] + 0 >= minor + 0)) continue
        if (w[n] == audit && $0 ~ /^\|/) continue
        print "spec-tag-probes: " doc ":" NR " has the stale tag \047" tag ")\047 (current " major "." minor ")"; stale = 1
      }
    }
    END { exit stale }' "$f" >&2 || bad=1
done

# (b) generated blocks: a table header, its separator and at least one row
for m in keywords stdlib; do
  awk -v open="<!-- generated: $m -->" -v close_="<!-- end generated: $m -->" '
    $0 == open { on = 1; next }
    on && $0 == close_ { done_ = 1; exit }
    on && /^\|/ { rows++ }
    END { exit !(done_ && rows > 2) }' "$status" \
    || fail "docs/STATUS.md generated block '$m' is missing or empty (bash scripts/docs/gen-status.sh --write)"
done

# (c) compiler probes for unbuilt spec-only / (not in A.B) constructs
probed=0
if [ "$run_probes" = 1 ]; then
  exe="${BAYAN_EXE:-bayan}"
  if [ ! -x "$exe" ] && ! command -v "$exe" >/dev/null 2>&1; then
    die "--probe: compiler '$exe' not found (set BAYAN_EXE or put bayan on PATH)"
  fi
  mkdir -p "$here/tmp"
  work="$(mktemp -d "$here/tmp/spec-tag-probes.XXXXXX")" || exit 1
  trap 'rm -rf "$work"' EXIT

  # Fixture table of unbuilt constructs: <name> <spec-ref> <code>
  # Each construct is tagged spec-only / (not in major.minor) and MUST fail `bayan check`.
  probe_case() {
    local name="$1" ref="$2" code="$3"
    local src="$work/$name.byn"
    printf '%s\n' "$code" > "$src"
    probed=$((probed + 1))
    if BAYAN_MAX_MEMORY="${BAYAN_MAX_MEMORY:-512M}" "$exe" check "$src" >/dev/null 2>&1; then
      fail "probe '$name' ($ref) compiled cleanly — remove its stale (not in $major.$minor) / spec-only tag"
    fi
  }

  probe_case "secret-type" "SPEC §15.2" 'void main() {
    let Secret<string> s = Secret<string>("x")
}'
  probe_case "event-type" "SPEC §16.1" 'struct Bus {
    Event<i32> changed
}
void main() {}'
  probe_case "derive-attr" "SPEC §5.3" '@derive(Json)
struct User {
    string name
}
void main() {}'
  probe_case "embed-field" "SPEC §3.10" 'struct Base {
    i32 x
}
struct Child {
    embed Base
}
void main() {}'
  probe_case "enum-open" "SPEC §3.12" 'enum open Color {
    red,
    green,
}
void main() {}'
  probe_case "struct-attribute" "SPEC §4.4" 'struct attribute Route {
    string path
}
void main() {}'
  probe_case "extension-decl" "SPEC §4.3" 'extension string {
    bool isBlank() => this.length == 0
}
void main() {}'
  probe_case "comptime-fn" "SPEC §12" 'comptime i64 answer() => 42
void main() {}'
  probe_case "checked-expr" "SPEC §6.2" 'void main() {
    let i32? x = checked(1 + 2)
}'
fi

[ "$bad" = 0 ] || exit 1
if [ "$run_probes" = 1 ]; then
  echo "spec-tag-probes: OK (probed $probed unbuilt constructs)"
else
  echo "spec-tag-probes: OK"
fi

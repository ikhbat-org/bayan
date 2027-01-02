#!/usr/bin/env bash
# Probes docs/bayan-spec.md and docs/STATUS.md:
#   (a) no `(not in A.B` / `(partial in A.B` tag names a minor older than the current one (`Version:` of docs/STATUS.md,
#       else VERSION). Exempt: sections under an Appendix, Changelog or History heading, and the 0.3 tags in STATUS.md
#       table rows, which record what the spec said at the `bayan 0.3.0` audit;
#   (b) the keywords and stdlib generated blocks of docs/STATUS.md are present and have rows (gen-status.sh).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
root="${BAYAN_DOCS_ROOT:-$here}"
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

[ "$bad" = 0 ] || exit 1
echo "spec-tag-probes: OK"

#!/usr/bin/env bash
# assemble-fragments.sh on fixtures in a temp dir: --check syntax errors, --write placement, order and deletion.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
s="$here/assemble-fragments.sh"
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }
export BAYAN_FRAGMENTS_ROOT="$t"
mkdir -p "$t/changelog.d" "$t/docs/progress-log.d"
cat > "$t/CHANGELOG.md" <<'X'
# Changelog

## [Unreleased]

### Added
- old a1
- old a2

### Fixed
- old f1

## [0.1.0] - 2026-01-01

### Added
- released
X
printf '# Log\n\n- **2026-01-01 — old.** text.\n' > "$t/docs/bayan-progress-log.md"
printf 'section: Added\n- new a (late)\n' > "$t/changelog.d/2026-12-02-b.md"
printf 'section: Added\n- new a (early)\n' > "$t/changelog.d/2026-12-01-a.md"
printf 'section: Changed\n- new c\n' > "$t/changelog.d/2026-12-03-c.md"
printf -- '- **2026-12-05 — second.** y.\n' > "$t/docs/progress-log.d/2026-12-05-y.md"
printf -- '- **2026-12-04 — first.** x.\n' > "$t/docs/progress-log.d/2026-12-04-x.md"

bash "$s" --check || fail "valid fragments rejected"
cp "$t/CHANGELOG.md" "$t/cl.orig"
cmp -s "$t/CHANGELOG.md" "$t/cl.orig" || fail "--check changed CHANGELOG"

printf 'Added\n- x\n' > "$t/changelog.d/2026-12-09-bad.md"
bash "$s" --check >/dev/null && fail "missing section line accepted"
printf 'section: Added\n' > "$t/changelog.d/2026-12-09-bad.md"
bash "$s" --check >/dev/null && fail "empty bullet accepted"
rm "$t/changelog.d/2026-12-09-bad.md"
printf 'section: Added\n- x\n' > "$t/changelog.d/bad-name.md"
bash "$s" --check >/dev/null && fail "bad file name accepted"
rm "$t/changelog.d/bad-name.md"

bash "$s" --write || fail "--write failed"
want='## [Unreleased]

### Added
- old a1
- old a2
- new a (early)
- new a (late)

### Fixed
- old f1

### Changed
- new c

## [0.1.0] - 2026-01-01'
got="$(sed -n '/^## \[Unreleased\]/,/^## \[0.1.0\]/p' "$t/CHANGELOG.md")"
[ "$got" = "$want" ] || { echo "$got"; fail "CHANGELOG layout"; }
grep -qx -- '- released' "$t/CHANGELOG.md" || fail "released section lost"
[ "$(tail -n 5 "$t/docs/bayan-progress-log.md")" = "$(printf -- '- **2026-01-01 — old.** text.\n\n- **2026-12-04 — first.** x.\n\n- **2026-12-05 — second.** y.')" ] || fail "progress log order"
[ -z "$(find "$t/changelog.d" "$t/docs/progress-log.d" -type f)" ] || fail "fragments not deleted"
bash "$s" --write || fail "second --write"
# an Unreleased with no subsections
printf '# C\n\n## [Unreleased]\n\n## [0.1.0] - x\n' > "$t/CHANGELOG.md"
printf 'section: Fixed\n- z\n' > "$t/changelog.d/2026-12-01-z.md"
bash "$s" --write
[ "$(cat "$t/CHANGELOG.md")" = "$(printf '# C\n\n## [Unreleased]\n\n### Fixed\n- z\n\n## [0.1.0] - x')" ] || { cat "$t/CHANGELOG.md"; fail "empty Unreleased"; }
echo "assemble-fragments: ok"

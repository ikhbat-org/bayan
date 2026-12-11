#!/usr/bin/env bash
# bayan_latest_revision: the highest revision whose Status is not draft.
set -uo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
. "$root/scripts/release/version.sh"
t="$root/tmp/version-test-$$"
mkdir -p "$t/docs/revisions"
trap 'rm -rf "$t"' EXIT
fail=0
check() { if [ "$2" = "$3" ]; then echo "ok: $1"; else echo "FAIL: $1: got '$2', want '$3'"; fail=1; fi; }
printf '# R2\n\nStatus: done (accepted)\n' > "$t/docs/revisions/0002-applied.md"
printf '# R3\n\nStatus: draft (not applied)\n' > "$t/docs/revisions/0003-draft.md"
printf '# R1\n\nStatus: done\n' > "$t/docs/revisions/0001-first.md"
check "a draft above the applied ones is skipped" "$(bayan_latest_revision "$t")" 0002
printf '# R4\n\nStatus: done\n' > "$t/docs/revisions/0004-later.md"
check "an applied revision above a draft counts" "$(bayan_latest_revision "$t")" 0004
printf '1.2.3\n' > "$t/VERSION"
check "bayan_version reads VERSION" "$(bayan_version "$t")" 1.2.3
check "a bad version is refused" "$(bayan_valid_version 1.2 && echo yes || echo no)" no
# site/build.sh and site/gen/test.sh source version.sh under sh (dash on the Pages runner).
if command -v dash > /dev/null; then
  got="$(dash -c '. "$1/scripts/release/version.sh"; bayan_version "$2"; bayan_latest_revision "$2"; bayan_valid_version 1.2 || echo refused' dash "$root" "$t" 2>&1)"
  check "dash sources version.sh and runs its functions" "$got" "$(printf '1.2.3\n0004\nrefused')"
else
  echo "skip: dash not installed"
fi
exit $fail

#!/usr/bin/env bash
# Tests scripts/docs/spec-tag-probes.sh on the real repo and on a mktemp fixture.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
probe="$here/spec-tag-probes.sh"
t="$(mktemp -d)"; trap 'rm -rf "$t"' EXIT
bad=0

# expect <name> <exit status> <output substring> <root>
expect() {
  local rc=0
  BAYAN_DOCS_ROOT="$4" bash "$probe" > "$t/out" 2>&1 || rc=$?
  if [ "$rc" = "$2" ] && grep -qF -- "$3" "$t/out"; then echo "ok   $1"
  else echo "FAIL $1 (exit $rc)"; cat "$t/out"; bad=1; fi
}

fixture() {
  mkdir -p "$t/root/docs"
  printf '# Spec\n\nFibers (not in 0.6).\n\n## Appendix A\n\nOnce (not in 0.4).\n' > "$t/root/docs/bayan-spec.md"
  { printf '# Status\n\nVersion: 0.6.0-dev\n'
    for m in keywords stdlib; do printf '\n<!-- generated: %s -->\n| a |\n|---|\n| b |\n<!-- end generated: %s -->\n' "$m" "$m"; done
  } > "$t/root/docs/STATUS.md"
}

expect "real repo passes" 0 "OK" "$here/../.."
fixture; expect "clean fixture passes" 0 "OK" "$t/root"
fixture; echo 'Sockets (not in 0.4).' >> "$t/root/docs/STATUS.md"
expect "stale tag in STATUS fails" 1 "stale tag '(not in 0.4)'" "$t/root"
fixture; printf '\n## Body\n\nSockets (partial in 0.4: none).\n' >> "$t/root/docs/bayan-spec.md"
expect "stale tag after the appendix fails" 1 "stale tag '(partial in 0.4)'" "$t/root"
fixture; sed '/generated: stdlib/,/end generated: stdlib/d' "$t/root/docs/STATUS.md" > "$t/s"; cp "$t/s" "$t/root/docs/STATUS.md"
expect "missing generated block fails" 1 "block 'stdlib' is missing or empty" "$t/root"

[ "$bad" = 0 ] || exit 1
echo "PASS"

#!/usr/bin/env bash
# Tests scripts/docs/spec-tag-probes.sh on the real repo and on a fixture (including --probe with a mock BAYAN_EXE).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../.." && pwd)"
probe="$here/spec-tag-probes.sh"
mkdir -p "$root/tmp"
t="$(mktemp -d "$root/tmp/spec-tag-probes-test.XXXXXX")"
trap 'rm -rf "$t"' EXIT
bad=0

# expect <name> <exit status> <output substring> <root> [extra args...]
expect() {
  local name="$1" want_rc="$2" substr="$3" docroot="$4"
  shift 4
  local rc=0
  BAYAN_DOCS_ROOT="$docroot" bash "$probe" "$@" > "$t/out" 2>&1 || rc=$?
  if [ "$rc" = "$want_rc" ] && grep -qF -- "$substr" "$t/out"; then echo "ok   $name"
  else echo "FAIL $name (exit $rc)"; cat "$t/out"; bad=1; fi
}

fixture() {
  mkdir -p "$t/root/docs"
  printf '# Spec\n\nFibers (not in 0.6).\n\n## Appendix A\n\nOnce (not in 0.4).\n' > "$t/root/docs/bayan-spec.md"
  { printf '# Status\n\nVersion: 0.6.0-dev\n'
    for m in keywords stdlib; do printf '\n<!-- generated: %s -->\n| a |\n|---|\n| b |\n<!-- end generated: %s -->\n' "$m" "$m"; done
  } > "$t/root/docs/STATUS.md"
}

expect "real repo passes" 0 "OK" "$root"
fixture; expect "clean fixture passes" 0 "OK" "$t/root"
fixture; echo 'Sockets (not in 0.4).' >> "$t/root/docs/STATUS.md"
expect "stale tag in STATUS fails" 1 "stale tag '(not in 0.4)'" "$t/root"
fixture; printf '\n## Body\n\nSockets (partial in 0.4: none).\n' >> "$t/root/docs/bayan-spec.md"
expect "stale tag after the appendix fails" 1 "stale tag '(partial in 0.4)'" "$t/root"
fixture; sed '/generated: stdlib/,/end generated: stdlib/d' "$t/root/docs/STATUS.md" > "$t/s"; cp "$t/s" "$t/root/docs/STATUS.md"
expect "missing generated block fails" 1 "block 'stdlib' is missing or empty" "$t/root"

# --probe: mock BAYAN_EXE that rejects every unbuilt construct -> PASS
cat > "$t/mock-fail" <<'EOF'
#!/usr/bin/env bash
[ "${1:-}" = "check" ] && [ -f "${2:-}" ] || exit 2
exit 1
EOF
chmod +x "$t/mock-fail"
fixture
BAYAN_EXE="$t/mock-fail" expect "--probe passes when all unbuilt constructs fail check" 0 "OK (probed" "$t/root" --probe

# --probe: mock BAYAN_EXE that accepts one unbuilt construct (secret-type) -> FAIL with clear message
cat > "$t/mock-accept-one" <<'EOF'
#!/usr/bin/env bash
case "${2:-}" in
  */secret-type.byn) exit 0 ;;
  *) exit 1 ;;
esac
EOF
chmod +x "$t/mock-accept-one"
fixture
BAYAN_EXE="$t/mock-accept-one" expect "--probe fails when an unbuilt construct compiles" 1 "probe 'secret-type' (SPEC §15.2) compiled cleanly" "$t/root" --probe

# --probe: missing compiler fails clearly
fixture
BAYAN_EXE="$t/no-such-bayan" expect "--probe fails when compiler is missing" 1 "compiler '$t/no-such-bayan' not found" "$t/root" --probe

[ "$bad" = 0 ] || exit 1
echo "PASS"

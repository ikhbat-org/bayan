#!/usr/bin/env bash
# Tests session-2026-12-14-wlt1.sh: a fake ssh runs the PowerShell body in local pwsh against a scratch directory
# (skipped with a note when pwsh is missing), or exits FAKE_RC without running it.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd -P)"
root="$(cd "$here/../.." && pwd -P)"
t="$root/tmp/cleanup-test-1214w"
rm -rf "$t"; mkdir -p "$t"
cat > "$t/fake-ssh" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$@" > "$FAKE_LOG"
echo "** WARNING: connection is not using a post-quantum key exchange algorithm."
if [ -n "${FAKE_RC:-}" ]; then exit "$FAKE_RC"; fi
exec pwsh -NoProfile -NonInteractive -Command "$3"
EOF
chmod +x "$t/fake-ssh"
export SESSION1214W_SSH="$t/fake-ssh" FAKE_LOG="$t/args"
s="$here/session-2026-12-14-wlt1.sh"
pass=0; fail=0
check() { if eval "$2"; then pass=$((pass+1)); else echo "FAIL: $1"; fail=$((fail+1)); fi; }

FAKE_RC=1 bash "$s" -e >/dev/null 2>&1 && rc=0 || rc=$?
check "remote failure under -e: exit 1" '[ $rc = 1 ]'
out=$(FAKE_RC=255 bash "$s" 2>&1) && rc=0 || rc=$?
check "remote failure in dry run: exit 0 with a note" '[ $rc = 0 ] && printf "%s" "$out" | grep -q "remote exit 255"'
check "default host wlt1" 'sed -n 2p "$t/args" | grep -qx wlt1'
bash "$s" --host -x >/dev/null 2>&1 && rc=0 || rc=$?
check "host starting with - refused" '[ $rc = 2 ]'
bash "$s" --bogus >/dev/null 2>&1 && rc=0 || rc=$?
check "unknown flag refused" '[ $rc = 2 ]'

if ! command -v pwsh >/dev/null; then
  echo "FAIL: pwsh not found, the PowerShell body cannot be tested"; fail=$((fail+1))
else
  g() { git -C "$1" -c user.name=t -c user.email=t@t -c core.hooksPath=/dev/null "${@:2}" >/dev/null 2>&1; }
  mkclone() {  # a clean clone of $t/origin at $1
    git clone -q "$t/origin" "$1"
  }
  setup() {
    rm -rf "$t/d"; mkdir -p "$t/d"
    for n in compiler.tar wlt1-repro.ps1 wlt1-mutex.ps1 async-mutex-cancel-waiting.byn; do touch "$t/d/$n"; done
    mkclone "$t/d/bayan-rel055w"
  }
  rm -rf "$t/origin"; mkdir "$t/origin"; g "$t/origin" init -q; g "$t/origin" commit -q --allow-empty -m one
  export SESSION1214W_DIR="$t/d"

  setup
  out=$(bash "$s" --release-clone 2>&1) && rc=0 || rc=$?
  check "dry run: exit 0" '[ $rc = 0 ]'
  check "dry run: lists the files and the clone" '[ $(printf "%s" "$out" | grep -c "^would remove") = 5 ]'
  check "dry run: nothing removed" '[ -e "$t/d/compiler.tar" ] && [ -d "$t/d/bayan-rel055w" ]'
  check "pq warning filtered" '! printf "%s" "$out" | grep -q post-quantum'

  out=$(bash "$s" -e 2>&1) && rc=0 || rc=$?
  check "execute without --release-clone: files removed, exit 0" '[ $rc = 0 ] && [ ! -e "$t/d/compiler.tar" ] && [ ! -e "$t/d/wlt1-mutex.ps1" ]'
  check "execute without --release-clone: clone kept" '[ -d "$t/d/bayan-rel055w" ] && printf "%s" "$out" | grep -q "pass --release-clone"'
  out=$(bash "$s" -e 2>&1) && rc=0 || rc=$?
  check "second run: skip lines, exit 0" '[ $rc = 0 ] && printf "%s" "$out" | grep -q "^skip:"'

  bash "$s" -e --release-clone >/dev/null 2>&1 && rc=0 || rc=$?
  check "clean clone removed" '[ $rc = 0 ] && [ ! -e "$t/d/bayan-rel055w" ]'

  setup; rm "$t/d/compiler.tar"; mkdir -p "$t/d/compiler.tar/x"
  out=$(bash "$s" -e 2>&1) && rc=0 || rc=$?
  check "loose name that is a directory: refused, kept, exit 1" '[ $rc = 1 ] && [ -d "$t/d/compiler.tar/x" ] && printf "%s" "$out" | grep -q "is not a file"'

  git clone -q "$t/origin" "$t/repo"; export SESSION1214W_REPO="$t/repo"
  head=$(git -C "$t/origin" rev-parse HEAD)
  setup; c="$t/d/bayan-rel055w"; g "$c" remote remove origin; g "$c" checkout -q --detach
  bash "$s" -e --release-clone >/dev/null 2>&1 && rc=0 || rc=$?
  check "no remote, no --pushed: refused" '[ $rc = 1 ] && [ -d "$c" ]'
  bash "$s" -e --release-clone --pushed "$head" >/dev/null 2>&1 && rc=0 || rc=$?
  check "no remote, --pushed HEAD: removed" '[ $rc = 0 ] && [ ! -e "$c" ]'
  setup; c="$t/d/bayan-rel055w"; g "$c" remote remove origin; g "$c" commit -q --allow-empty -m extra
  bash "$s" -e --release-clone --pushed "$head" >/dev/null 2>&1 && rc=0 || rc=$?
  check "--pushed with a commit past it: refused" '[ $rc = 1 ] && [ -d "$c" ]'
  bash "$s" --release-clone --pushed zz12345 >/dev/null 2>&1 && rc=0 || rc=$?
  check "--pushed not hex: exit 2" '[ $rc = 2 ]'
  bash "$s" --release-clone --pushed "${head:0:12}" >/dev/null 2>&1 && rc=0 || rc=$?
  check "--pushed short sha: exit 2" '[ $rc = 2 ]'
  extra=$(git -C "$c" rev-parse HEAD)
  bash "$s" --release-clone --pushed "$extra" >/dev/null 2>&1 && rc=0 || rc=$?
  check "--pushed not on origin: exit 2" '[ $rc = 2 ]'

  for kind in dirty unpushed detached reflogonly stash nogit emptygit; do
    setup; c="$t/d/bayan-rel055w"
    case $kind in
      dirty) echo x > "$c/new.txt" ;;
      unpushed) g "$c" commit -q --allow-empty -m local ;;
      detached) g "$c" checkout -q --detach; g "$c" commit -q --allow-empty -m local ;;
      reflogonly) g "$c" checkout -q --detach; g "$c" commit -q --allow-empty -m local; g "$c" checkout -q - ;;
      stash) echo x > "$c/f"; g "$c" add f; g "$c" stash ;;
      nogit) rm -rf "$c/.git" ;;
      emptygit) rm -rf "$c/.git"; mkdir "$c/.git"; g "$t/d" init -q ;;
    esac
    out=$(bash "$s" -e --release-clone 2>&1) && rc=0 || rc=$?
    check "$kind clone: refused, kept, exit 1" '[ $rc = 1 ] && [ -d "$c" ] && printf "%s" "$out" | grep -q "^refuse: "'
    rm -rf "$t/d/.git"
  done
fi

rm -rf "$t"
echo "$pass passed, $fail failed"
[ $fail = 0 ]

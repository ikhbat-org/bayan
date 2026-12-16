#!/usr/bin/env bash
# Tests the stage-1 cache in scripts/test.sh's need_driver: a copy of test.sh in a scratch repo under tmp/, with a stub pinned-bayan.sh
# whose "compiler" writes a stub driver (no real build) and the runtime part stubbed. BAYAN_RESULT_CACHE=record makes the run build
# the driver for its key. Same tree: the driver is built once and then copied; a change in src/, another BAYAN_CC or zig version: a miss;
# a dirty src: built every time and never stored. bash 3.2.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR BAYAN_EXE PINNED_BAYAN
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p "$root/tmp"; t="$(mktemp -d "$root/tmp/need-driver-test.XXXXXX")"
trap 'rm -rf "$t"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null

r="$t/repo"; mkdir -p "$r/scripts/ci" "$r/src" "$r/bootstrap" "$r/lib" "$r/runtime"; cd "$r"
cp "$root/scripts/test.sh" "$root/scripts/stage1-cache.sh" scripts/; cp "$root/scripts/ci/env.sh" scripts/ci/
echo a > src/a; echo b > bootstrap/b; echo c > lib/c; echo d > runtime/d; printf 'tmp/\n' > .gitignore
# the pinned compiler: `build ... -o X` writes a driver that answers the result-cache key and counts the build
printf '#!/bin/sh\necho "%s/pinned"\n' "$t" > scripts/pinned-bayan.sh
cat > "$t/pinned" <<STUB
#!/bin/sh
while [ \$# -gt 0 ]; do [ "\$1" = -o ] && o=\$2; shift; done
echo build >> "$t/builds"
printf '#!/bin/sh\necho "key: 0123abcd"\n' > "\$o"; chmod +x "\$o"
STUB
chmod +x "$t/pinned"
printf '#!/bin/sh\nexit 0\n' > "$t/runtime"; chmod +x "$t/runtime"
printf '#!/bin/sh\n[ "$1" != --version ] || echo "stubcc ${STUB_VERSION:-1}"\n' > "$t/cc"; chmod +x "$t/cc"
git init -q -b scratch .; git add -A; git commit -qm "test: one"
export BAYAN_CC="$t/cc" TEST_SH_RUNTIME="$t/runtime" BAYAN_RESULT_CACHE=record BAYAN_RESULT_CACHE_DIR="$t/store"
builds() { if [ -f "$t/builds" ]; then echo $(($(wc -l < "$t/builds"))); else echo 0; fi; }
run() { "$BASH" scripts/test.sh --only runtime > "$t/out" 2>&1 || fail "$1: exit $?: $(cat "$t/out")"; ! grep -q 'key unavailable' "$t/out" || fail "$1: no driver: $(cat "$t/out")"; }

run miss;  [ "$(builds)" = 1 ] || fail "the first run built $(builds) times"
run hit;   [ "$(builds)" = 1 ] || fail "the same tree was rebuilt"
echo a2 > src/a; git commit -qam "test: src"
run src;   [ "$(builds)" = 2 ] || fail "a change in src/ did not miss"
STUB_VERSION=2 run cc; [ "$(builds)" = 3 ] || fail "another BAYAN_CC version hit the cache"
# no BAYAN_CC: zig on PATH is the compiler, so its version is the identity
mkdir -p "$t/zbin"; printf '#!/bin/sh\necho "${ZIG_VERSION:-0.1}"\n' > "$t/zbin/zig"; chmod +x "$t/zbin/zig"
unset BAYAN_CC; export PATH="$t/zbin:$PATH"
run zig;  [ "$(builds)" = 4 ] || fail "a zig on PATH did not miss"
run zig2; [ "$(builds)" = 4 ] || fail "the same zig missed"
ZIG_VERSION=0.2 run zig3; [ "$(builds)" = 5 ] || fail "a zig upgrade hit the cache"
export BAYAN_CC="$t/cc"
echo a3 > src/a
run dirty; [ "$(builds)" = 6 ] || fail "a dirty src hit the cache"
run dirty2; [ "$(builds)" = 7 ] || fail "a dirty src was stored"
echo ok

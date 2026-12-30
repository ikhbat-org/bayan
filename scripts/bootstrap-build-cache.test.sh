#!/usr/bin/env bash
# Tests scripts/bootstrap-build.sh --cache and scripts/stage1-cache.sh (the helper scripts/test.sh's need_driver caches the pinned build
# with) in a scratch repo under tmp/ with a stub C compiler whose stage 0 is a stub that
# "builds" stage 1 (no real compiler is built): a first run builds, the same tree hits, a change in src/ misses, a change outside
# src, bootstrap, lib and runtime hits, a dirty src bypasses the cache (reads and writes nothing), another C compiler misses. bash 3.2.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR BAYAN_STAGE1_CACHE BOOTSTRAP_STAGE0_OPT
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
mkdir -p "$root/tmp"; t="$(mktemp -d "$root/tmp/bootstrap-build-cache-test.XXXXXX")"
trap 'rm -rf "$t"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
export GIT_CEILING_DIRECTORIES="$root/tmp" GIT_CONFIG_GLOBAL=/dev/null GIT_CONFIG_NOSYSTEM=1
export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.hooksPath GIT_CONFIG_VALUE_0=/dev/null
# the stub compiler builds nothing with zig, and the scratch repo has no scripts/hosts/env-check.sh
export BOOTSTRAP_ZIG_ANY=1

r="$t/repo"; mkdir -p "$r/scripts" "$r/src/driver" "$r/bootstrap" "$r/lib" "$r/runtime" "$r/docs"; cd "$r"
cp "$root/scripts/bootstrap-build.sh" "$root/scripts/stage1-cache.sh" scripts/
echo a > src/driver/main.byn; echo b > bootstrap/bayan.c; echo c > lib/l; echo d > runtime/r; echo e > docs/d
printf 'tmp/\n.cache/\n' > .gitignore
git init -q -b scratch .; git add -A; git commit -qm "test: one"

# stub compiler: its output is a stage 0 that, given `build ... -o X`, writes X and counts a build
cat > "$t/cc" <<'STUB'
#!/bin/bash
[ "${1:-}" != --version ] || { echo "stubcc ${STUB_VERSION:-1}"; exit 0; }
while [ $# -gt 0 ]; do [ "$1" = -o ] && out=$2; shift; done
printf '#!/bin/bash\nwhile [ $# -gt 0 ]; do [ "$1" = -o ] && o=$2; shift; done\necho build >> "%s/builds"\necho stage1 > "$o"; chmod +x "$o"\n' "$T" > "$out"
chmod +x "$out"
STUB
chmod +x "$t/cc"
export T="$t" CC="$t/cc"
cdir="$r/.cache/stage1"
builds() { if [ -f "$t/builds" ]; then echo $(($(wc -l < "$t/builds"))); else echo 0; fi; }
run() { rm -rf "$t/o"; "$BASH" scripts/bootstrap-build.sh --cache --out "$t/o" > "$t/out" 2>&1 || fail "$1: exit $?: $(cat "$t/out")"; [ "$(cat "$(tail -n 1 "$t/out")")" = stage1 ] || fail "$1: no stage 1 at the printed path: $(cat "$t/out")"; }
entries() { find "$cdir" -maxdepth 1 -mindepth 1 -type d ! -name '.*' 2>/dev/null | wc -l | tr -d ' '; }

run miss;  [ "$(builds)" = 1 ] || fail "the first run built $(builds) times"
[ "$(entries)" = 1 ] || fail "the first run stored $(entries) entries"
grep -qx "Signature: 8a477f597d28d172789f06886806bc55" <<<"$(head -1 "$cdir/CACHEDIR.TAG")" || fail "stage1 cache has no CACHEDIR.TAG"
run hit;   [ "$(builds)" = 1 ] || fail "the same tree was rebuilt"

# Spec 039 R13: a second worktree shares <git-common-dir>/../.cache/stage1 and hits immediately with 0 builds
git worktree add -q --detach "$t/wt2" HEAD
(cd "$t/wt2" && "$BASH" scripts/bootstrap-build.sh --cache --out "$t/o-wt2" > "$t/out-wt2" 2>&1) || fail "wt2 run failed: $(cat "$t/out-wt2")"
[ "$(builds)" = 1 ] || fail "second worktree rebuilt instead of hitting shared cache"
[ "$(cat "$(tail -n 1 "$t/out-wt2")")" = stage1 ] || fail "wt2 did not get stage1 binary"
# Spec 039 R14: stage0-opt returns -O0 for zig and -O1 for cc, and changing it changes the key
[ "$(bash scripts/stage1-cache.sh stage0-opt zig)" = "-O0" ] || fail "zig stage0-opt was not -O0"
[ "$(bash scripts/stage1-cache.sh stage0-opt cc)" = "-O1" ] || fail "cc stage0-opt was not -O1"
k_o1="$(BOOTSTRAP_STAGE0_OPT=-O1 bash scripts/stage1-cache.sh key)"
k_o0="$(BOOTSTRAP_STAGE0_OPT=-O0 bash scripts/stage1-cache.sh key)"
[ "$k_o1" != "$k_o0" ] || fail "stage0-opt did not differentiate keys"
git worktree remove --force "$t/wt2"

echo e2 > docs/d; git commit -qam "test: docs"
run docs;  [ "$(builds)" = 1 ] || fail "a change outside the keyed directories rebuilt"

echo a2 > src/driver/main.byn; git commit -qam "test: src"
run src;   [ "$(builds)" = 2 ] || fail "a change in src/ did not miss"
[ "$(entries)" = 2 ] || fail "the src change stored $(entries) entries"

echo a3 > src/driver/main.byn
run dirty; [ "$(builds)" = 3 ] || fail "a dirty src hit the cache"
[ "$(entries)" = 2 ] || fail "a dirty src stored an entry"
run dirty2; [ "$(builds)" = 4 ] || fail "a dirty src hit the cache the second time"
git checkout -q -- src

STUB_VERSION=2 run cc; [ "$(builds)" = 5 ] || fail "another C compiler hit the cache"
run back;  [ "$(builds)" = 5 ] || fail "the first compiler's entry was lost"

# without --cache nothing is read or stored
rm -rf "$t/o"; n=$(entries); "$BASH" scripts/bootstrap-build.sh --out "$t/o" > /dev/null 2>&1 || fail "a plain run failed"
[ "$(builds)" = 6 ] && [ "$(entries)" = "$n" ] || fail "a run without --cache used the cache"

# the helper with explicit identity and 6-entry LRU eviction + 2-hour grace (Spec 039 R13)
sc=scripts/stage1-cache.sh; git add -A; git commit -qm "test: clean" >/dev/null 2>&1 || true
printf '#!/bin/sh\necho pinned-built\n' > "$t/drv"; chmod +x "$t/drv"
k1="$(bash $sc key "pinned /p/a")" || fail "a clean tree has no key"
! bash $sc get "$k1" "$t/got" || fail "an empty cache hit"
bash $sc put "$k1" "$t/drv"; bash $sc get "$k1" "$t/got" && [ "$("$t/got")" = pinned-built ] || fail "a stored build was not copied back"
[ "$(bash $sc key "pinned /p/a")" = "$k1" ] || fail "the key is not stable"
[ "$(bash $sc key "pinned /p/b")" != "$k1" ] || fail "another pinned path has the same key"
echo a9 > src/driver/main.byn; bash $sc key "pinned /p/a" > "$t/dk" && fail "a dirty src has a key"
git commit -qam "test: src again"; k2="$(bash $sc key "pinned /p/a")"; [ "$k2" != "$k1" ] || fail "a src change kept the key"
! bash $sc get "$k2" "$t/got2" || fail "a src change hit"
for d in "$cdir"/*/; do [ -d "$d" ] && touch -t 201901010000 "$d"; done
for i in 1 2 3 4 5 6 7 8; do bash $sc put "k$i" "$t/drv"; touch -t "20200101000$i" "$cdir/k$i"; done
bash $sc put "k9" "$t/drv"
[ "$(entries)" = 6 ] || fail "the cache kept $(entries) entries, want 6"
echo ok

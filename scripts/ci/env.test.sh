#!/usr/bin/env bash
# Tests scripts/ci/env.sh: unset, ZIG_GLOBAL_CACHE_DIR is <root>/tmp/zig-global; a set one is passed through; the default's o/,
# past 2000 entries, loses an old main.o-only entry and keeps one holding libcompiler_rt.a; its tmp/ loses the entries older than a
# day and keeps a fresh one; sourcing it twice, under the caller's
# set -euo pipefail (in a bash of its own: a $( ) left of `||` runs with errexit off), changes nothing and leaves none of its variables. A copy under $tmp/fake makes the default $tmp/fake/tmp/zig-global,
# so the checkout's own cache is not touched.
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/env-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }
mkdir -p "$tmp/fake/scripts/ci"; cp "$root/scripts/ci/env.sh" "$tmp/fake/scripts/ci/"
env_sh="$tmp/fake/scripts/ci/env.sh"
z="$tmp/fake/tmp/zig-global"

got="$(unset ZIG_GLOBAL_CACHE_DIR; . "$env_sh"; printenv ZIG_GLOBAL_CACHE_DIR)" || fail "sourcing with ZIG_GLOBAL_CACHE_DIR unset failed"
[ "$got" = "$z" ] || fail "an unset ZIG_GLOBAL_CACHE_DIR is not <root>/tmp/zig-global: $got"
got="$(export ZIG_GLOBAL_CACHE_DIR="$tmp/own"; . "$env_sh"; printenv ZIG_GLOBAL_CACHE_DIR)" || fail "sourcing with ZIG_GLOBAL_CACHE_DIR set failed"
[ "$got" = "$tmp/own" ] || fail "a set ZIG_GLOBAL_CACHE_DIR was not passed through: $got"
got="$(ZIG_GLOBAL_CACHE_DIR="$tmp/plain"; . "$env_sh"; printenv ZIG_GLOBAL_CACHE_DIR)" || fail "sourcing with an unexported value failed"
[ "$got" = "$tmp/plain" ] || fail "a set but unexported ZIG_GLOBAL_CACHE_DIR was not exported: $got"

# 2001 old main.o-only entries, rt (the oldest) holding libcompiler_rt.a, and one written now: the trim keeps the newest 1500 plus
# the recent one, and rt.
mkdir -p "$z/o" "$tmp/own/o"
(cd "$z/o" && seq 1 2001 | xargs mkdir && seq 1 2001 | sed 's#$#/main.o#' | xargs touch \
  && mkdir rt && touch rt/libcompiler_rt.a && touch -t 202001010000 * && touch -t 201901010000 rt && mkdir new)
(cd "$tmp/own/o" && seq 1 2001 | xargs mkdir && touch -t 202001010000 *)
mkdir -p "$z/h"; printf '0 1 2 abc /w/tmp/x/main.c\n' > "$z/h/prog.txt"; printf '0 1 2 abc /zig/lib/compiler_rt.zig\n' > "$z/h/rt.txt"
mkdir -p "$z/tmp/old" "$z/tmp/young"; touch "$z/tmp/old/f" "$z/tmp/stale"; touch -t 202001010000 "$z/tmp/old" "$z/tmp/stale"
# a bash of its own: errexit is off in a $( ) and in anything left of `||`, so only a new process sources it under -e
left="$(env -u ZIG_GLOBAL_CACHE_DIR "$BASH" -c 'set -euo pipefail; . "$1"; . "$1"; set | grep -E "^zig_(o|h|keep|gone|e|other|tmp)=" || true' _ "$env_sh")" \
  || fail "sourcing twice under set -euo pipefail failed"
[ -z "$left" ] || fail "env.sh left its variables set: $left"
[ "$(ls -A "$z/o" | wc -l | tr -d ' ')" = 1502 ] || fail "the default o/ has $(ls -A "$z/o" | wc -l | tr -d ' ') entries, not 1502"
[ "$(ls -A "$z/o" | grep -cxE '[0-9]+')" = 1500 ] || fail "the main.o-only entries past the newest 1500 were not trimmed"
[ -f "$z/o/rt/libcompiler_rt.a" ] || fail "the o/ entry holding libcompiler_rt.a was trimmed"
[ -d "$z/o/new" ] || fail "an o/ entry written in the last 10 minutes was trimmed"
[ ! -e "$z/h/prog.txt" ] || fail "a manifest naming main.c outlived the o/ trim"
[ -f "$z/h/rt.txt" ] || fail "a manifest naming only zig's sources was removed"
[ ! -e "$z/tmp/old" ] && [ ! -e "$z/tmp/stale" ] || fail "a tmp/ entry older than a day was not removed"
[ -d "$z/tmp/young" ] || fail "a tmp/ entry written now was removed"
# Sourced again, nothing more goes: 1502 is under the threshold.
(unset ZIG_GLOBAL_CACHE_DIR; . "$env_sh") || fail "a third source failed"
[ "$(ls -A "$z/o" | wc -l | tr -d ' ')" = 1502 ] || fail "a second trim removed more entries"
# An entry rm cannot remove (a file a running zig holds) does not fail a caller under set -e; the rest of the trim still runs.
mkdir -p "$tmp/fake2/scripts/ci"; cp "$env_sh" "$tmp/fake2/scripts/ci/"; l="$tmp/fake2/tmp/zig-global"; mkdir -p "$l/o"
(cd "$l/o" && seq 1 2001 | xargs mkdir && seq 1 2001 | sed 's#$#/main.o#' | xargs touch && touch -t 202001010000 * && touch -t 201901010000 1)
chmod 555 "$l/o/1"
got="$(env -u ZIG_GLOBAL_CACHE_DIR "$BASH" -c 'set -euo pipefail; . "$1"; echo after' _ "$tmp/fake2/scripts/ci/env.sh")" || got="failed"
chmod 755 "$l/o/1"
[ "$got" = after ] || fail "an entry rm could not remove failed the caller under set -e: $got"
[ "$(ls -A "$l/o" | wc -l | tr -d ' ')" = 1501 ] || fail "the trim stopped at the entry it could not remove: $(ls -A "$l/o" | wc -l | tr -d ' ') left"
(export ZIG_GLOBAL_CACHE_DIR="$tmp/own"; . "$env_sh") || fail "sourcing with a caller's cache failed"
[ "$(ls -A "$tmp/own/o" | wc -l | tr -d ' ')" = 2001 ] || fail "a caller-set ZIG_GLOBAL_CACHE_DIR was trimmed"
echo "env.test: ok"

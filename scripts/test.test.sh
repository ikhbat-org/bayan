#!/usr/bin/env bash
# Tests scripts/test.sh with each part replaced by a stub (TEST_SH_*): all passing exits 0 with one pass line per part;
# one failing exits 1 naming it, after the parts behind it ran; --jobs reaches the golden part; --only runs one part;
# --skip golden runs the others; --shard i/n reaches only the golden part as BAYAN_TEST_SHARD; a bad --jobs, --only, --skip
# or --shard exits 2; an unstubbed golden/bayan/parity part with no zig, or a zig other than .zig-version's, exits 2 before any part runs; the default zig cache's o/ is trimmed once over 2000 entries to 1500 plus recent entries, a caller-set one is not.
# units.tsv (spec 020 T3): a failing run keeps its log directory, so each units.tsv case fails one part to read its rows back: one row
# per part in part order, tab-separated part/outcome/tests/seconds, the tests counted from the part's own output, a skip row for a
# part --skip leaves out or --only excludes. The parts skip() itself routes out (parity and scripts on Windows, reached by a fake
# uname) get that row too, under --only and under --skip.
# The result cache (spec 020 T9), with a stand-in for result-cache.byn: off prints `result cache: off` and calls nothing; another
# value exits 2; a key that cannot be computed runs every part with no lookup or store; the per-hit sample rule (the first 5% of
# sha256 of commit + part; a run may rerun none); every part a hit runs only the sample and reports the others from their entries; a failing sample fails the run with
# SOUNDNESS:; misses run and are stored; record never looks up; under on and record a part gets a new empty BAYAN_CACHE and no
# variable off the allow-list.
# BAYAN_TEST_KEEP_UNITS=1 keeps the log directory and units.tsv of a passing run; without it none is kept.
# No driver is built: every part is stubbed.
set -euo pipefail
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_COMMON_DIR
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@t GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@t
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
s="$root/scripts/test.sh"
mkdir -p "$root/tmp"; tmp="$(mktemp -d "$root/tmp/test-sh-test.XXXXXX")"
trap 'rm -rf "$tmp"' EXIT
fail() { echo "FAIL: $1" >&2; exit 1; }

# stub <name> <exit>: records its arguments in $tmp/<name>.args and exits <exit>.
stub() { printf '#!/bin/sh\necho "$@" > "%s/%s.args"\nexit %s\n' "$tmp" "$1" "$2" > "$tmp/$1"; chmod +x "$tmp/$1"; }
for p in golden bayan parity scripts repo runtime docs; do stub "$p" 0; done
export TEST_SH_GOLDEN="$tmp/golden" TEST_SH_BAYAN="$tmp/bayan" TEST_SH_PARITY="$tmp/parity" TEST_SH_SCRIPTS="$tmp/scripts" TEST_SH_REPO="$tmp/repo" TEST_SH_RUNTIME="$tmp/runtime" TEST_SH_DOCS="$tmp/docs"
unset BAYAN_EXE

rc=0; out="$("$BASH" "$s" --jobs 3 2>&1)" || rc=$?
[ $rc = 0 ] || fail "all parts passing exited $rc: $out"
for p in golden bayan parity scripts repo runtime docs; do
  [ "$(grep -c "^test: $p  *pass " <<<"$out")" = 1 ] || fail "no one pass line for $p: $out"
done
[ "$(cat "$tmp/golden.args")" = "--jobs 3" ] || fail "--jobs 3 did not reach the golden part: $(cat "$tmp/golden.args")"
# --golden-case reaches the golden part as the runner's --only, and is refused with the result cache
"$BASH" "$s" --only golden --jobs 3 --golden-case run/ --golden-case cli/ >/dev/null 2>&1 || fail "--golden-case failed"
[ "$(cat "$tmp/golden.args")" = "--jobs 3 --only run/ --only cli/" ] || fail "--golden-case did not reach the golden part: $(cat "$tmp/golden.args")"
rc=0; BAYAN_RESULT_CACHE=on "$BASH" "$s" --only golden --golden-case run/ >/dev/null 2>&1 || rc=$?
[ $rc = 2 ] || fail "--golden-case with the result cache exited $rc, not 2"
! grep -q 'units kept' <<<"$out" || fail "a passing run without BAYAN_TEST_KEEP_UNITS kept its units: $out"
# BAYAN_TEST_KEEP_UNITS=1 keeps units.tsv (one row per part) on a passing run
rc=0; out="$(BAYAN_TEST_KEEP_UNITS=1 "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 0 ] || fail "a passing run with BAYAN_TEST_KEEP_UNITS=1 exited $rc: $out"
kept="$(sed -n 's#^test: units kept in \(.*\)$#\1#p' <<<"$out")"
case "$kept" in "$root"/tmp/test.*) ;; (*) fail "no kept log directory in the passing run: $out" ;; esac
[ "$(wc -l < "$kept/units.tsv" | tr -d ' ')" = 7 ] || fail "the kept units.tsv has not one row per part: $(cat "$kept/units.tsv")"
rm -rf "$kept"

# zig preflight: an unstubbed golden, bayan or parity part with no zig on PATH (TEST_SH_ZIG names a missing command) exits 2
# before any part runs, naming the parts; stubbed, skipped or excluded parts and TEST_SH_NO_ZIG=1 do not stop it.
rm -f "$tmp"/*.args
stub drv 0  # BAYAN_EXE stand-in: should the preflight not stop the run, the unstubbed parts call this, never a real driver
rc=0; out="$(TEST_SH_ZIG=no-such-zig-cmd BAYAN_EXE="$tmp/drv" env -u TEST_SH_GOLDEN "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 2 ] || fail "no zig with golden unstubbed exited $rc, not 2: $out"
grep -q 'zig is not on PATH; the parts golden have' <<<"$out" || fail "the zig preflight does not name golden: $out"
! ls "$tmp"/*.args >/dev/null 2>&1 || fail "a part ran after the zig preflight failed: $(ls "$tmp")"
rc=0; out="$(TEST_SH_ZIG=no-such-zig-cmd "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 0 ] || fail "no zig with every part stubbed exited $rc: $out"
rc=0; out="$(TEST_SH_ZIG=no-such-zig-cmd BAYAN_EXE="$tmp/drv" env -u TEST_SH_GOLDEN "$BASH" "$s" --skip golden 2>&1)" || rc=$?
[ $rc = 0 ] || fail "no zig with the unstubbed golden part skipped exited $rc: $out"
rc=0; out="$(TEST_SH_ZIG=no-such-zig-cmd BAYAN_EXE="$tmp/drv" env -u TEST_SH_GOLDEN "$BASH" "$s" --only runtime 2>&1)" || rc=$?
[ $rc = 0 ] || fail "no zig under --only runtime exited $rc: $out"
rm -f "$tmp"/*.args
rc=0; out="$(TEST_SH_ZIG=no-such-zig-cmd BAYAN_EXE="$tmp/drv" env -u TEST_SH_GOLDEN -u TEST_SH_BAYAN -u TEST_SH_PARITY "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q 'the parts golden bayan parity have' <<<"$out" || fail "no zig with golden, bayan and parity unstubbed did not stop naming all three (exit $rc): $out"
for p in bayan parity; do
  rc=0; out="$(TEST_SH_ZIG=no-such-zig-cmd BAYAN_EXE="$tmp/drv" env -u TEST_SH_BAYAN -u TEST_SH_PARITY "$BASH" "$s" --only $p 2>&1)" || rc=$?
  [ $rc = 2 ] && grep -q "the parts $p have" <<<"$out" || fail "no zig with $p unstubbed under --only $p did not stop naming it (exit $rc): $out"
done
! ls "$tmp"/*.args >/dev/null 2>&1 || fail "a part ran after the zig preflight failed: $(ls "$tmp")"
# parity never runs on Windows, so an unstubbed parity part there does not need zig: a fake uname makes os=windows.
mkdir -p "$tmp/zwbin"; printf '#!/bin/sh\necho MINGW64_NT-10.0-19045\n' > "$tmp/zwbin/uname"; chmod +x "$tmp/zwbin/uname"
rc=0; out="$(PATH="$tmp/zwbin:$PATH" TEST_SH_ZIG=no-such-zig-cmd BAYAN_EXE="$tmp/drv" env -u TEST_SH_PARITY "$BASH" "$s" --only parity 2>&1)" || rc=$?
[ $rc = 0 ] || fail "no zig with parity unstubbed on windows exited $rc, not 0: $out"
rm -f "$tmp"/*.args
rc=0; out="$(TEST_SH_ZIG=no-such-zig-cmd TEST_SH_NO_ZIG=1 BAYAN_EXE="$tmp/golden" env -u TEST_SH_GOLDEN "$BASH" "$s" --only golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ -f "$tmp/golden.args" ] || fail "TEST_SH_NO_ZIG=1 did not run the golden part without zig (exit $rc): $out"
# a zig of another version than .zig-version stops an unstubbed golden part too, before it runs; TEST_SH_ZIG_ANY=1 lets it run;
# the pinned version runs
pin="$(tr -d ' \r\n' < "$root/.zig-version")"
printf '#!/bin/sh\necho 0.0.1\n' > "$tmp/oldzig"; printf '#!/bin/sh\necho %s\n' "$pin" > "$tmp/pinzig"; chmod +x "$tmp/oldzig" "$tmp/pinzig"
rm -f "$tmp"/*.args
rc=0; out="$(TEST_SH_ZIG="$tmp/oldzig" BAYAN_EXE="$tmp/golden" env -u TEST_SH_GOLDEN "$BASH" "$s" --only golden 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "is '0.0.1', .zig-version pins $pin" <<<"$out" && grep -q 'need the pinned zig' <<<"$out" \
  || fail "a zig of another version did not stop the golden part (exit $rc): $out"
! [ -f "$tmp/golden.args" ] || fail "the golden part ran with the wrong zig"
rc=0; out="$(TEST_SH_ZIG="$tmp/oldzig" TEST_SH_ZIG_ANY=1 BAYAN_EXE="$tmp/golden" env -u TEST_SH_GOLDEN "$BASH" "$s" --only golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ -f "$tmp/golden.args" ] || fail "TEST_SH_ZIG_ANY=1 did not run the golden part with another zig (exit $rc): $out"
rm -f "$tmp"/*.args
rc=0; out="$(TEST_SH_ZIG="$tmp/pinzig" BAYAN_EXE="$tmp/golden" env -u TEST_SH_GOLDEN "$BASH" "$s" --only golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ -f "$tmp/golden.args" ] || fail "the pinned zig did not run the golden part (exit $rc): $out"

rm -f "$tmp"/*.args; stub bayan 1
rc=0; out="$("$BASH" "$s" --jobs 2 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/bayan\.log).*#\1#p' <<<"$out")"; case "$logs" in "$root"/tmp/test.*) rm -rf "$logs" ;; esac
[ $rc = 1 ] || fail "a failing part exited $rc, not 1: $out"
grep -q '^test: bayan  *FAIL ' <<<"$out" || fail "the failing part has no FAIL line: $out"
grep -qx 'test: FAILED bayan' <<<"$out" || fail "the failing part is not named at the end: $out"
[ -f "$tmp/parity.args" ] && [ -f "$tmp/scripts.args" ] && [ -f "$tmp/runtime.args" ] || fail "the parts after a failing one did not run: $out"

rm -f "$tmp"/*.args; stub bayan 0
printf '#!/bin/sh\necho "failed run/early-case"\necho "  ✗ a test block"\nseq 1 30\nexit 3\n' > "$tmp/golden"; chmod +x "$tmp/golden"
rc=0; out="$("$BASH" "$s" --only golden 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"; case "$logs" in "$root"/tmp/test.*) rm -rf "$logs" ;; esac
grep -qx '    failed run/early-case' <<<"$out" || fail "a failed case above the log's last 20 lines is not printed: $out"
grep -qx '      ✗ a test block' <<<"$out" || fail "a failed test block above the log's last 20 lines is not printed: $out"
stub golden 0

rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --only runtime --jobs 5 2>&1)" || rc=$?
[ $rc = 0 ] || fail "--only runtime exited $rc: $out"
[ -f "$tmp/runtime.args" ] && [ ! -f "$tmp/golden.args" ] && [ ! -f "$tmp/bayan.args" ] && [ ! -f "$tmp/parity.args" ] && [ ! -f "$tmp/scripts.args" ] \
  && [ ! -f "$tmp/repo.args" ] || fail "--only runtime ran another part: $out"

# --skip golden runs the other five parts; --shard i/n reaches the golden part as BAYAN_TEST_SHARD and no other part, a caller's
# value included (the bayan part's test blocks start the runner).
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --skip golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ ! -f "$tmp/golden.args" ] && ! grep -q '^test: golden ' <<<"$out" || fail "--skip golden ran the golden part (exit $rc): $out"
for p in bayan parity scripts repo runtime docs; do
  [ -f "$tmp/$p.args" ] || fail "--skip golden did not run $p: $out"
done
for p in golden bayan parity scripts repo runtime docs; do
  printf '#!/bin/sh\necho "${BAYAN_TEST_SHARD-unset}" > "%s/%s.shard"\n' "$tmp" "$p" > "$tmp/$p"; chmod +x "$tmp/$p"
done
rc=0; out="$(BAYAN_TEST_SHARD=9/9 "$BASH" "$s" --shard 2/5 2>&1)" || rc=$?
[ $rc = 0 ] || fail "--shard 2/5 exited $rc: $out"
[ "$(cat "$tmp/golden.shard")" = 2/5 ] || fail "the golden part saw BAYAN_TEST_SHARD=$(cat "$tmp/golden.shard"), not 2/5"
for p in bayan parity scripts repo runtime docs; do
  [ "$(cat "$tmp/$p.shard")" = unset ] || fail "the $p part saw BAYAN_TEST_SHARD=$(cat "$tmp/$p.shard")"
done
grep -q '^test: golden  *pass .*shard 2/5' <<<"$out" || fail "the golden summary line does not name the shard: $out"
for v in 0/4 5/4 a/b 3 /4 4/ 1/65 1/3/3 ""; do
  rc=0; out="$("$BASH" "$s" --shard "$v" --only golden 2>&1)" || rc=$?
  if [ -z "$v" ]; then
    [ $rc = 0 ] || fail "an empty --shard exited $rc: $out"
  else
    [ $rc = 2 ] && grep -q "^test.sh: --shard expects i/n" <<<"$out" || fail "--shard '$v' exited $rc: $out"
  fi
done
rc=0; "$BASH" "$s" --skip nope >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "--skip nope exited $rc, not 2"
for p in golden bayan parity scripts repo runtime docs; do stub "$p" 0; done


printf '#!/bin/sh\necho "$ZIG_GLOBAL_CACHE_DIR" > "%s/zig.dir"\n' "$tmp" > "$tmp/runtime"; chmod +x "$tmp/runtime"
rc=0; (unset ZIG_GLOBAL_CACHE_DIR; "$BASH" "$s" --only runtime >/dev/null 2>&1) || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/zig.dir")" = "$root/tmp/zig-global" ] || fail "an unset ZIG_GLOBAL_CACHE_DIR is not tmp/zig-global: $(cat "$tmp/zig.dir")"
rc=0; ZIG_GLOBAL_CACHE_DIR="$tmp/own-zig" "$BASH" "$s" --only runtime >/dev/null 2>&1 || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/zig.dir")" = "$tmp/own-zig" ] || fail "a set ZIG_GLOBAL_CACHE_DIR was replaced: $(cat "$tmp/zig.dir")"
stub runtime 0

# the default zig cache's o/ is trimmed once over 2000 entries to the newest 1500 plus any written in the last 10 minutes; a copy of
# test.sh under $tmp/fake makes $tmp/fake/tmp/zig-global the default, so the checkout's own cache is not touched. Entries hold
# a main.o; rt, the oldest, holds zig's libcompiler_rt.a and is kept (laws-nightly 44901747519).
mkdir -p "$tmp/fake/scripts/ci" "$tmp/fake/tmp/zig-global/o" "$tmp/own-zig/o"; cp "$s" "$tmp/fake/scripts/test.sh"; cp "$root/scripts/ci/env.sh" "$tmp/fake/scripts/ci/"
(cd "$tmp/fake/tmp/zig-global/o" && seq 1 2001 | xargs mkdir && seq 1 2001 | sed 's#$#/main.o#' | xargs touch \
  && mkdir rt && touch rt/libcompiler_rt.a && touch -t 202001010000 * && touch -t 201901010000 rt && mkdir new)
(cd "$tmp/own-zig/o" && seq 1 2001 | xargs mkdir && touch -t 202001010000 *)
# h/ manifests name inputs, not o/ entries: one naming main.c must go with the trim (else a hit fails FileNotFound), one
# naming only zig's own sources stays.
mkdir -p "$tmp/fake/tmp/zig-global/h"
printf '0 1 2 abc /w/tmp/x/main.c\n' > "$tmp/fake/tmp/zig-global/h/prog.txt"
printf '0 1 2 abc /zig/lib/compiler_rt.zig\n' > "$tmp/fake/tmp/zig-global/h/rt.txt"
# zig 0.17 writes a path NUL-terminated among bytes that are not UTF-8 (a UTF-8 locale stops BSD tr at them); zig's own
# gccmain.c and a prefix like main.c.o are not main.c.
printf '\273\224\001\000/w/tmp/y/bayan-rt.c\000\273\224' > "$tmp/fake/tmp/zig-global/h/bin"
printf '\001\000/zig/lib/libc/mingw/crt/gccmain.c\000\000' > "$tmp/fake/tmp/zig-global/h/gcc"
printf '\001\000/w/tmp/y/main.c.o\000' > "$tmp/fake/tmp/zig-global/h/ext"
rc=0; (unset ZIG_GLOBAL_CACHE_DIR; LC_ALL=en_US.UTF-8 "$BASH" "$tmp/fake/scripts/test.sh" --only runtime >/dev/null 2>&1) || rc=$?
[ ! -e "$tmp/fake/tmp/zig-global/h/prog.txt" ] || fail "a zig manifest naming main.c outlived the o/ trim"
[ ! -e "$tmp/fake/tmp/zig-global/h/bin" ] || fail "a NUL-terminated zig manifest naming bayan-rt.c outlived the o/ trim"
[ -f "$tmp/fake/tmp/zig-global/h/rt.txt" ] || fail "a zig manifest naming only zig's sources was removed"
[ -f "$tmp/fake/tmp/zig-global/h/gcc" ] || fail "a zig manifest naming zig's gccmain.c was removed"
[ -f "$tmp/fake/tmp/zig-global/h/ext" ] || fail "a zig manifest naming main.c.o was removed"
[ $rc = 0 ] || fail "test.sh with an old zig cache exited $rc"
[ "$(ls -A "$tmp/fake/tmp/zig-global/o" | wc -l | tr -d ' ')" = 1502 ] || fail "the default zig cache's o/ has $(ls -A "$tmp/fake/tmp/zig-global/o" | wc -l) entries, not 1502"
[ -d "$tmp/fake/tmp/zig-global/o/new" ] || fail "an o/ entry written in the last 10 minutes was trimmed"
[ -f "$tmp/fake/tmp/zig-global/o/rt/libcompiler_rt.a" ] || fail "the o/ entry holding zig's libcompiler_rt.a was trimmed"
rc=0; ZIG_GLOBAL_CACHE_DIR="$tmp/own-zig" "$BASH" "$s" --only runtime >/dev/null 2>&1 || rc=$?
[ $rc = 0 ] && [ "$(ls -A "$tmp/own-zig/o" | wc -l | tr -d ' ')" = 2001 ] || fail "a caller-set ZIG_GLOBAL_CACHE_DIR was trimmed (exit $rc)"
rc=0; "$BASH" "$s" --jobs 0 >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "--jobs 0 exited $rc, not 2"
rc=0; "$BASH" "$s" --only nope >/dev/null 2>&1 || rc=$?; [ $rc = 2 ] || fail "--only nope exited $rc, not 2"

# the repo part (spec 020 T13c): --only repo runs TEST_SH_REPO alone, --skip repo runs the rest; without the TEST_SH_ stubs the
# scripts part runs script-tests.sh's groups with no-repo and the repo part the same groups with only-repo.
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --only repo 2>&1)" || rc=$?
[ $rc = 0 ] && [ -f "$tmp/repo.args" ] && grep -q '^test: repo  *pass ' <<<"$out" || fail "--only repo did not run TEST_SH_REPO (exit $rc): $out"
for p in golden bayan parity scripts runtime; do [ ! -f "$tmp/$p.args" ] || fail "--only repo ran $p: $out"; done
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --skip repo 2>&1)" || rc=$?
[ $rc = 0 ] && [ ! -f "$tmp/repo.args" ] && ! grep -q '^test: repo  *pass ' <<<"$out" || fail "--skip repo ran the repo part (exit $rc): $out"
for p in golden bayan parity scripts runtime; do [ -f "$tmp/$p.args" ] || fail "--skip repo did not run $p: $out"; done
printf '#!/bin/sh\necho "$@" >> "%s/st.args"\necho "script-tests: 0 passed (bash x)"\n' "$tmp" > "$tmp/fake/scripts/ci/script-tests.sh"
# docs is its own part (spec 020 T13b): the scripts part gets the groups less `docs`, the docs part runs `script-tests.sh docs` when
# the groups hold it (Linux by default; none on macOS), and a script test never runs in both. A caller's groups still decide.
# Columns: groups, the scripts part's arguments, the docs part's ("-" when it did not run script-tests.sh).
dflt="unix|unix no-repo|-"; [ "$(uname -s)" = Linux ] && dflt="unix docs|unix no-repo|docs"
for c in "$dflt" "fast docs|fast no-repo|docs" "fast|fast no-repo|-" "docs|-|docs" "slow docs|slow no-repo|docs" "quick|quick no-repo|-"; do
  g=${c%%|*}; rest=${c#*|}; wantS=${rest%%|*}; wantD=${rest#*|}
  [ "$c" != "$dflt" ] || g=""
  rm -f "$tmp/st.args"; : > "$tmp/st.args"
  rc=0; out="$(env -u TEST_SH_SCRIPTS -u TEST_SH_REPO -u TEST_SH_DOCS SCRIPT_TESTS_GROUPS="$g" "$BASH" "$tmp/fake/scripts/test.sh" --skip golden 2>&1)" || rc=$?
  [ $rc = 0 ] || fail "SCRIPT_TESTS_GROUPS='$g' exited $rc: $out"
  gs=${g:-${c%%|*}}
  gotS=$(awk '$NF == "no-repo"' "$tmp/st.args"); gotR=$(awk '$NF == "only-repo"' "$tmp/st.args"); gotD=$(awk '$NF != "no-repo" && $NF != "only-repo"' "$tmp/st.args")
  [ "$wantS" != - ] || wantS=""; [ "$wantD" != - ] || wantD=""
  [ "$gotS" = "$wantS" ] || fail "SCRIPT_TESTS_GROUPS='$g': the scripts part ran script-tests.sh with '$gotS', not '$wantS': $out"
  [ "$gotR" = "$gs only-repo" ] || fail "SCRIPT_TESTS_GROUPS='$g': the repo part ran script-tests.sh with '$gotR': $out"
  [ "$gotD" = "$wantD" ] || fail "SCRIPT_TESTS_GROUPS='$g': the docs part ran script-tests.sh with '$gotD', not '$wantD': $out"
  if [ -n "$wantD" ]; then grep -q '^test: docs  *pass' <<<"$out" || fail "SCRIPT_TESTS_GROUPS='$g': no docs pass line: $out"
  else grep -q '^test: docs  *skip' <<<"$out" || fail "SCRIPT_TESTS_GROUPS='$g': no docs skip line: $out"; fi
done

# The Linux default whatever the host: a fake uname makes os=linux, so the scripts part runs `unix` and the docs part `docs`.
mkdir -p "$tmp/lbin"; printf '#!/bin/sh\necho Linux\n' > "$tmp/lbin/uname"; chmod +x "$tmp/lbin/uname"
: > "$tmp/st.args"
rc=0; out="$(PATH="$tmp/lbin:$PATH" env -u SCRIPT_TESTS_GROUPS -u TEST_SH_SCRIPTS -u TEST_SH_REPO -u TEST_SH_DOCS "$BASH" "$tmp/fake/scripts/test.sh" --skip golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/st.args")" = "unix no-repo
unix docs only-repo
docs" ] || fail "on Linux the parts ran script-tests.sh with $(cat "$tmp/st.args") (exit $rc): $out"

# --only scripts on Linux keeps the docs group in the scripts part (callers know no docs part word)
: > "$tmp/st.args"
rc=0; out="$(PATH="$tmp/lbin:$PATH" env -u SCRIPT_TESTS_GROUPS -u TEST_SH_SCRIPTS -u TEST_SH_REPO -u TEST_SH_DOCS "$BASH" "$tmp/fake/scripts/test.sh" --only scripts 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/st.args")" = "unix docs no-repo" ] || fail "--only scripts on Linux ran script-tests.sh with $(cat "$tmp/st.args") (exit $rc): $out"

# The macOS default whatever the host: a fake uname makes os=unix, so the groups are `unix` and the docs part is skipped with its line.
mkdir -p "$tmp/mbin"; printf '#!/bin/sh\necho Darwin\n' > "$tmp/mbin/uname"; chmod +x "$tmp/mbin/uname"
: > "$tmp/st.args"
rc=0; out="$(PATH="$tmp/mbin:$PATH" env -u SCRIPT_TESTS_GROUPS -u TEST_SH_SCRIPTS -u TEST_SH_REPO -u TEST_SH_DOCS "$BASH" "$tmp/fake/scripts/test.sh" --skip golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/st.args")" = "unix no-repo
unix only-repo" ] || fail "on macOS the parts ran script-tests.sh with $(cat "$tmp/st.args") (exit $rc): $out"
grep -q '^test: docs  *skip .*do not hold docs' <<<"$out" || fail "on macOS the docs part has no skip line naming why: $out"
# a macOS caller who names docs still gets its own docs part
: > "$tmp/st.args"
rc=0; out="$(PATH="$tmp/mbin:$PATH" SCRIPT_TESTS_GROUPS="fast docs" env -u TEST_SH_SCRIPTS -u TEST_SH_REPO -u TEST_SH_DOCS "$BASH" "$tmp/fake/scripts/test.sh" --skip golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(cat "$tmp/st.args")" = "fast no-repo
fast docs only-repo
docs" ] || fail "on macOS with SCRIPT_TESTS_GROUPS='fast docs' the parts ran script-tests.sh with $(cat "$tmp/st.args") (exit $rc): $out"

# No script test runs twice: the docs part runs `script-tests.sh docs` unfiltered and the repo part the groups' repo tests, so no
# docs-group file may be a repo test; the scripts part's no-repo groups never hold docs-group files (the table above).
docsfiles="$(cd "$root" && eval "$(grep '^docs=(' scripts/ci/script-tests.sh)" && printf '%s\n' "${docs[@]}")"
[ -n "$docsfiles" ] || fail "no docs=( line in scripts/ci/script-tests.sh"
repofiles="$(cd "$root" && bash scripts/ci/script-tests.sh list only-repo)"
[ -n "$repofiles" ] || fail "script-tests.sh list only-repo printed nothing"
printf '%s\n' "$docsfiles" > "$tmp/docs-files"
twice="$(grep -Fx -f "$tmp/docs-files" <<<"$repofiles" || true)"
[ -z "$twice" ] || fail "docs-group tests the repo part runs too: $twice"
# and no docs-group file is in unix or slow, which the scripts part runs beside the docs part: `list` prints the three groups'
# files, so a file in two of them is printed twice (review 020-t13b).
twice="$(cd "$root" && bash scripts/ci/script-tests.sh list | sort | uniq -d)"
[ -z "$twice" ] || fail "tests in two of the unix, slow and docs groups, so run by two parts: $twice"

# units.tsv (spec 020 T3): a row per part in part order, tab-separated <part>\t<outcome>\t<tests>\t<seconds>, the tests counted
# from the part's own output, a skip row for a part --skip leaves out or --only excludes. Every part but golden passes or is
# skipped, so the run keeps its log directory and the rows can be read back; an all-pass run's directory (removed with its
# logs) is every case above that leaves no test.* behind.
tab="$(printf '\t')"
printf '#!/bin/sh\necho "passed lex/a"\necho "passed lex/b"\necho "failed run/c"\nexit 1\n' > "$tmp/golden"; chmod +x "$tmp/golden"
printf '#!/bin/sh\necho "== src/lexer"\necho "◆ 2 passed · ✗ 1 failed · 0.9s"\necho "== lib/std/core"\necho "◆ 5 passed · 1.2s"\n' > "$tmp/bayan"; chmod +x "$tmp/bayan"
printf '#!/bin/sh\necho "PASS cli-build 4 cases"\necho "PASS cli-dist 2 cases"\n' > "$tmp/parity"; chmod +x "$tmp/parity"
printf '#!/bin/sh\necho "== scripts/ci/env.test.sh"\necho "env.test: all passed"\necho "script-tests: 1 passed (bash 3.2.57)"\n' > "$tmp/scripts"; chmod +x "$tmp/scripts"
printf '#!/bin/sh\necho "== scripts/test.test.sh"\necho "== scripts/ci/bash32-parse.test.sh"\necho "script-tests: 2 passed (bash 3.2.57)"\n' > "$tmp/repo"; chmod +x "$tmp/repo"
printf '#!/bin/sh\necho "7 ok, 0 failed, 1 skipped"\n' > "$tmp/runtime"; chmod +x "$tmp/runtime"
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --skip parity --jobs 3 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing run: $out" ;; esac
[ -f "$logs/units.tsv" ] || fail "the failing run wrote no units.tsv in $logs: $out"
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing golden part exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | wc -l | tr -d ' ')" = 7 ] || fail "units.tsv has $(printf '%s\n' "$rows" | wc -l) rows, not one per part: $rows"
[ "$(printf '%s\n' "$rows" | cut -f 1 | tr '\n' ' ')" = "golden bayan parity scripts repo runtime docs " ] || fail "units.tsv rows are not one per part in part order: $rows"
n=0
while IFS= read -r row; do
  n=$((n + 1))
  printf '%s\n' "$row" | awk -F '\t' 'NF != 4 { exit 1 }' || fail "units.tsv row $n does not have four tab-separated fields: $row"
  printf '%s\n' "$row" | awk -F '\t' '$2 !~ /^(pass|fail|skip|timeout|crash)$/ { exit 1 }' \
    || fail "units.tsv row $n's outcome is not pass, fail, skip, timeout or crash: $row"
  printf '%s\n' "$row" | awk -F '\t' '$4 !~ /^[0-9]+$/ || $3 !~ /^[0-9]+$/ { exit 1 }' \
    || fail "units.tsv row $n's tests or seconds is not a whole number: $row"
done <<<"$rows"
grep -qx "golden${tab}fail${tab}3${tab}[0-9]*" <<<"$rows" || fail "the failing golden part has no fail row with its case count: $rows"
grep -qx "bayan${tab}pass${tab}8${tab}[0-9]*" <<<"$rows" || fail "the bayan part's row does not count its two module summaries: $rows"
grep -qx "parity${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part --skip left out has no skip row: $rows"
grep -qx "scripts${tab}pass${tab}1${tab}[0-9]*" <<<"$rows" || fail "the scripts part's row does not take its count from script-tests' own line: $rows"
grep -qx "repo${tab}pass${tab}2${tab}[0-9]*" <<<"$rows" || fail "the repo part's row does not take its count from script-tests' own line: $rows"
grep -qx "runtime${tab}pass${tab}8${tab}[0-9]*" <<<"$rows" || fail "the runtime part's row does not sum its ok, failed and skipped: $rows"

# --only leaves the other parts out with skip rows; the runtime part fails without run.sh's summary line, so its row counts the
# ok/FAIL/skip lines of its own output.
printf '#!/bin/sh\necho "ok io-run-posix"\necho "FAIL std-fs-cases.c: exit 3"\necho "skip cov-flush.c: no counters"\nexit 4\n' > "$tmp/runtime"; chmod +x "$tmp/runtime"
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --only runtime 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/runtime\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing run: $out" ;; esac
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing runtime part exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | wc -l | tr -d ' ')" = 7 ] || fail "an --only run has $(printf '%s\n' "$rows" | wc -l) rows, not one per part: $rows"
grep -qx "runtime${tab}fail${tab}3${tab}[0-9]*" <<<"$rows" || fail "the runtime part's row does not count its ok, FAIL and skip lines: $rows"
for p in golden bayan parity scripts repo docs; do
  grep -qx "$p${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part --only excluded has no skip row: $rows"
done

# A part skip() routes out (parity and scripts on Windows; runtime with no C compiler cannot be faked here) still gets a skip row
# when --only excludes it or --skip leaves it out: a fake uname first in PATH makes os=windows, and with their stub variables empty
# both route through skip(), whose guards sit before the row.
mkdir -p "$tmp/bin"
printf '#!/bin/sh\necho MINGW64_NT-10.0-19045\n' > "$tmp/bin/uname"; chmod +x "$tmp/bin/uname"
rm -f "$tmp"/*.args; stub golden 1; stub bayan 0; stub runtime 0
rc=0; out="$(PATH="$tmp/bin:$PATH" TEST_SH_PARITY= TEST_SH_SCRIPTS= TEST_SH_REPO= "$BASH" "$s" --only golden 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing windows run: $out" ;; esac
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing golden part on windows exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | wc -l | tr -d ' ')" = 7 ] || fail "a windows --only run has $(printf '%s\n' "$rows" | wc -l) rows, not one per part: $rows"
for p in bayan parity scripts repo runtime docs; do
  grep -qx "$p${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part skip() skipped on windows has no skip row under --only: $rows"
done
rm -f "$tmp"/*.args
rc=0; out="$(PATH="$tmp/bin:$PATH" TEST_SH_ZIG=no-such-zig-cmd TEST_SH_PARITY= TEST_SH_SCRIPTS= TEST_SH_REPO= TEST_SH_DOCS= SCRIPT_TESTS_GROUPS="unix docs" "$BASH" "$s" --skip scripts 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/golden\.log).*#\1#p' <<<"$out")"
case "$logs" in "$root"/tmp/test.*) ;; (*) fail "no log directory in the failing windows run: $out" ;; esac
rows="$(cat "$logs/units.tsv")"; rm -rf "$logs"
[ $rc = 1 ] || fail "the failing golden part on windows exited $rc, not 1: $out"
[ "$(printf '%s\n' "$rows" | cut -f 1 | tr '\n' ' ')" = "golden bayan parity scripts repo runtime docs " ] \
  || fail "a windows --skip run's rows are not one per part in part order: $rows"
grep -qx "parity${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part skip() skipped on windows has no skip row: $rows"
grep -qx "scripts${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the part skip() skipped on windows has no skip row under --skip: $rows"
grep -qx "repo${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the repo part is not skipped on windows: $rows"
grep -q "^test: repo  *skip .*the script tests run on the Linux and macOS jobs only" <<<"$out" || fail "the repo part on windows has no skip line naming why: $out"
# docs too, even when the caller's groups name it (T13b)
grep -qx "docs${tab}skip${tab}0${tab}0" <<<"$rows" || fail "the docs part is not skipped on windows: $rows"
grep -q "^test: docs  *skip .*the script tests run on the Linux and macOS jobs only" <<<"$out" || fail "the docs part on windows has no skip line naming why: $out"
[ ! -f "$tmp/docs.args" ] || fail "the docs part ran on windows: $out"
rm -rf "$tmp/bin"
for p in golden bayan parity scripts repo runtime docs; do stub "$p" 0; done

# The result cache (spec 020 T9). A stand-in for result-cache.byn (TEST_SH_RESULT_CACHE) logs each call to $tmp/rc.calls and
# answers from files in $tmp/rc: nokey makes `key` unavailable (exit 2), hit-<part> makes `lookup` a hit of entry e<part>, whose
# entry is under BAYAN_RESULT_CACHE_DIR, bar-<part> a barred miss, anything else a miss; `store` keeps its units.tsv row in
# $tmp/rc/stored-<part>. Every run here passes, so its log directory is gone, unless a case says otherwise.
mkdir -p "$tmp/rc"
cat > "$tmp/rcache" <<EOF
#!/bin/sh
echo "\$*" >> "$tmp/rc.calls"
echo "\$1 \${BAYAN_TEST_SHARD-unset}" >> "$tmp/rc.shard"
case "\$1" in
  key) [ ! -f "$tmp/rc/nokey" ] || { echo "result cache: key unavailable: no zig on this host"; exit 2; }; echo "key: 0123abcd" ;;
  lookup) if [ -f "$tmp/rc/hit-\$2" ]; then echo "hit \$2 e\$2"; elif [ -f "$tmp/rc/bar-\$2" ]; then echo "miss \$2: barred: never row: reads the clock"
    else echo "miss \$2: no entry"; fi ;;
  store) awk -F '\t' -v p="\$2" '\$1 == p' "\$3" > "$tmp/rc/stored-\$2"; echo "stored \$2 e\$2" ;;
esac
EOF
chmod +x "$tmp/rcache"
export TEST_SH_RESULT_CACHE="$tmp/rcache" BAYAN_RESULT_CACHE_DIR="$tmp/store"
unset BAYAN_RESULT_CACHE
for p in golden bayan parity scripts repo runtime docs; do
  mkdir -p "$tmp/store/v1/parts/$p"
  printf '{"version":1,"part":"%s","tests":[{"name":"%s","count":12,"seconds":3}],"recorded":{"commit":"abcdef0123456789","date":"2026-11-29T10:00:00Z","host":"mb1"},"checksum":"x"}' \
    "$p" "$p" > "$tmp/store/v1/parts/$p/e$p.json"
done
rc_reset() { rm -rf "$tmp/rc" "$tmp/rc.calls" "$tmp"/*.args; mkdir -p "$tmp/rc"; touch "$tmp/rc.calls"; }
ran() { local p r=""; for p in golden bayan parity scripts repo runtime docs; do [ ! -f "$tmp/$p.args" ] || r="$r $p"; done; echo "$r"; }

# off, unset or named: one `result cache: off` line and no call to the tool; another value is a usage error naming the three.
for v in unset off; do
  rc_reset
  rc=0; if [ $v = unset ]; then out="$("$BASH" "$s" 2>&1)" || rc=$?; else out="$(BAYAN_RESULT_CACHE=off "$BASH" "$s" 2>&1)" || rc=$?; fi
  [ $rc = 0 ] && [ "$(grep -cx 'result cache: off' <<<"$out")" = 1 ] || fail "BAYAN_RESULT_CACHE $v has no one 'result cache: off' line (exit $rc): $out"
  [ ! -s "$tmp/rc.calls" ] || fail "BAYAN_RESULT_CACHE $v called the result cache: $(cat "$tmp/rc.calls")"
  [ "$(ran)" = " golden bayan parity scripts repo runtime docs" ] || fail "BAYAN_RESULT_CACHE $v did not run every part: $(ran)"
done
rc=0; out="$(BAYAN_RESULT_CACHE=yes "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "BAYAN_RESULT_CACHE must be off, on or record, got 'yes'" <<<"$out" || fail "BAYAN_RESULT_CACHE=yes exited $rc: $out"

# A host whose key cannot be computed says so and runs every part, looking nothing up and storing nothing (R12).
for v in on record; do
  rc_reset; touch "$tmp/rc/nokey" "$tmp/rc/hit-golden"
  rc=0; out="$(BAYAN_RESULT_CACHE=$v "$BASH" "$s" 2>&1)" || rc=$?
  [ $rc = 0 ] || fail "$v with no key exited $rc: $out"
  grep -qx 'result cache: key unavailable: no zig on this host' <<<"$out" || fail "$v with no key does not say why: $out"
  [ "$(cat "$tmp/rc.calls")" = "key $root" ] || fail "$v with no key called more than key once: $(cat "$tmp/rc.calls")"
  [ "$(ran)" = " golden bayan parity scripts repo runtime docs" ] || fail "$v with no key did not run every part: $(ran)"
done

# in_sample: the first 5% of the range of a hit's SHA-256(commit + part), per hit (R16, Q1291 (b)): the first 8 hex digits times 20 under 2^32.
eval "$(grep '^in_sample() ' "$s")"
for c in 00000000:0 0ccccccc:0 0ccccccd:1 ffffffff:1; do
  in_sample "${c%%:*}" && got=0 || got=1
  [ $got = "${c#*:}" ] || fail "in_sample ${c%%:*} is $got (0 in), not ${c#*:}"
done

# on, every part a hit: the key once, one lookup per part, the hits whose sha256 of HEAD's commit + part is in the first 5% run and are
# stored, the others are reported from their entries and not started. A fake git on PATH gives HEAD's commit: one where some parts
# are sampled and one where none are.
sha() { if command -v sha256sum >/dev/null 2>&1; then printf '%s' "$1" | sha256sum; else printf '%s' "$1" | shasum -a 256; fi | cut -d ' ' -f 1; }
mkdir -p "$tmp/gbin"; realgit="$(command -v git)"
printf '#!/bin/sh\n[ "$1 $2" = "rev-parse HEAD" ] && { echo "$FAKE_COMMIT"; exit 0; }\nexec %s "$@"\n' "$realgit" > "$tmp/gbin/git"; chmod +x "$tmp/gbin/git"
smp_of() { local p r=""; for p in golden bayan parity scripts repo runtime docs; do in_sample "$(sha "$1$p")" && r="$r $p"; done; echo "$r"; }
c0=""; c1=""; i=0
while [ -z "$c0" ] || [ -z "$c1" ]; do
  i=$((i + 1)); [ $i -lt 3000 ] || fail "no fake commit with and without a sample in 3000"
  if [ -z "$(smp_of "c$i")" ]; then [ -n "$c0" ] || c0="c$i"; else [ -n "$c1" ] || c1="c$i"; fi
done
smp="$(smp_of "$c1")"; first="${smp# }"; first="${first%% *}"; nsmp=$(echo $smp | wc -w | tr -d ' ')
rc_reset; for p in golden bayan parity scripts repo runtime docs; do touch "$tmp/rc/hit-$p"; done
rc=0; out="$(FAKE_COMMIT=$c1 PATH="$tmp/gbin:$PATH" BAYAN_RESULT_CACHE=on "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 0 ] || fail "on with every part a hit exited $rc: $out"
[ "$(grep -c '^key ' "$tmp/rc.calls")" = 1 ] && [ "$(grep -c '^lookup ' "$tmp/rc.calls")" = 7 ] \
  || fail "on did not compute the key once and look each part up once: $(cat "$tmp/rc.calls")"
[ "$(ran)" = "$smp" ] || fail "on with every part a hit ran$(ran), not the sample$smp"
[ "$(grep '^store ' "$tmp/rc.calls" | cut -d ' ' -f 2 | tr '\n' ' ')" = "${smp# } " ] || fail "on stored other than the sample$smp: $(cat "$tmp/rc.calls")"
grep -qx "$first${tab}pass${tab}0${tab}[0-9]*" "$tmp/rc/stored-$first" || fail "the sample's stored row is not its pass: $(cat "$tmp/rc/stored-$first")"
for p in golden bayan parity scripts repo runtime docs; do
  case "$smp " in (*" $p "*) continue ;; esac
  grep -q "^test: $p  *reused  *0s  12 tests from abcdef01 2026-11-29T10:00:00Z mb1, not run" <<<"$out" || fail "the hit $p has no reused summary line: $out"
  grep -qx "reused $p (12 tests) from abcdef01 2026-11-29T10:00:00Z mb1" <<<"$out" || fail "the hit $p has no report line: $out"
done
grep -qx "result cache: $((7 - nsmp)) parts ($(((7 - nsmp) * 12)) tests) reused from cache, $nsmp parts run, $nsmp reused parts rerun as a sample, 0 barred" <<<"$out" \
  || fail "on with every part a hit has no count line: $out"

# no hit in the first 5%: nothing runs and nothing is stored (a run may rerun none)
rc_reset; for p in golden bayan parity scripts repo runtime docs; do touch "$tmp/rc/hit-$p"; done
rc=0; out="$(FAKE_COMMIT=$c0 PATH="$tmp/gbin:$PATH" BAYAN_RESULT_CACHE=on "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 0 ] && [ -z "$(ran)" ] && ! grep -q '^store ' "$tmp/rc.calls" \
  && grep -qx 'result cache: 7 parts (84 tests) reused from cache, 0 parts run, 0 reused parts rerun as a sample, 0 barred' <<<"$out" \
  || fail "on with every part a hit and none sampled did not reuse all seven (exit $rc, ran$(ran)): $out"

# The sample that does not pass fails the run with a SOUNDNESS: line and its bar row, and its fail row goes to store.
rc_reset; for p in golden bayan parity scripts repo runtime docs; do touch "$tmp/rc/hit-$p"; done; stub "$first" 1
rc=0; out="$(FAKE_COMMIT=$c1 PATH="$tmp/gbin:$PATH" BAYAN_RESULT_CACHE=on "$BASH" "$s" 2>&1)" || rc=$?
logs="$(sed -n "s#.*log: \(.*\)/$first\.log).*#\1#p" <<<"$out")"; case "$logs" in "$root"/tmp/test.*) rm -rf "$logs" ;; esac
[ $rc = 1 ] && grep -q "^SOUNDNESS: $first: entry e$first was a reused pass and did not pass" <<<"$out" \
  && grep -q "^bar${tab}$first${tab}" <<<"$out" || fail "a failing sample did not fail the run with SOUNDNESS: (exit $rc): $out"
grep -qx "$first${tab}fail${tab}0${tab}[0-9]*" "$tmp/rc/stored-$first" || fail "the failing sample's row did not go to store: $out"
stub "$first" 0

# on, every part a miss but one barred: every part runs and is stored from its pass row; the barred one is counted.
rc_reset; touch "$tmp/rc/bar-scripts"
rc=0; out="$(BAYAN_RESULT_CACHE=on "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(ran)" = " golden bayan parity scripts repo runtime docs" ] || fail "on with every part a miss exited $rc, ran$(ran): $out"
for p in golden bayan parity scripts repo runtime docs; do
  grep -qx "$p${tab}pass${tab}0${tab}[0-9]*" "$tmp/rc/stored-$p" 2>/dev/null || fail "the miss $p was not stored from its pass row: $out"
done
grep -qx 'result cache: 0 parts (0 tests) reused from cache, 7 parts run, 0 reused parts rerun as a sample, 1 barred' <<<"$out" \
  || fail "on with every part a miss has no count line: $out"

# docs barred (the tree's never row, T13b): every other part a hit, docs a barred miss: docs runs every time and is counted barred.
rc_reset; for p in golden bayan parity scripts repo runtime; do touch "$tmp/rc/hit-$p"; done; touch "$tmp/rc/bar-docs"
rc=0; out="$(BAYAN_RESULT_CACHE=on "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 0 ] && [ -f "$tmp/docs.args" ] && grep -q ', 1 barred$' <<<"$out" && grep -q '^test: docs  *pass' <<<"$out" \
  || fail "a barred docs part did not run (exit $rc): $out"
[ "$(awk -F '\t' '$1 == "never" && $2 == "docs"' "$root/scripts/selfhost/result-cache.tsv" | wc -l | tr -d ' ')" = 1 ] \
  || fail "result-cache.tsv has no one never row for docs"

# --only scripts with docs in the groups: the scripts part runs docs too, so a cached `scripts` pass (stored by a run that split docs
# out) is not reused; without docs in the groups it is.
rc_reset; touch "$tmp/rc/hit-scripts"
rc=0; out="$(FAKE_COMMIT=$c0 PATH="$tmp/gbin:$PATH" SCRIPT_TESTS_GROUPS="unix docs" BAYAN_RESULT_CACHE=on "$BASH" "$s" --only scripts 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(ran)" = " scripts" ] || fail "--only scripts with docs in the groups reused a cached pass (exit $rc, ran$(ran)): $out"
rc_reset; touch "$tmp/rc/hit-scripts"
rc=0; out="$(FAKE_COMMIT=$c0 PATH="$tmp/gbin:$PATH" SCRIPT_TESTS_GROUPS="unix" BAYAN_RESULT_CACHE=on "$BASH" "$s" --only scripts 2>&1)" || rc=$?
[ $rc = 0 ] && [ -z "$(ran)" ] || fail "--only scripts without docs in the groups did not reuse a cached pass (exit $rc, ran$(ran)): $out"
# `quick` holds the docs group, so its scripts part runs docs and a cached `scripts` pass is not reused either (review 020-t13b).
rc_reset; touch "$tmp/rc/hit-scripts"
rc=0; out="$(FAKE_COMMIT=$c0 PATH="$tmp/gbin:$PATH" SCRIPT_TESTS_GROUPS="quick" BAYAN_RESULT_CACHE=on "$BASH" "$s" --only scripts 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(ran)" = " scripts" ] || fail "--only scripts with quick in the groups reused a cached pass (exit $rc, ran$(ran)): $out"
rc_reset; touch "$tmp/rc/hit-scripts"
rc=0; out="$(FAKE_COMMIT=$c0 PATH="$tmp/gbin:$PATH" SCRIPT_TESTS_GROUPS="quick" BAYAN_RESULT_CACHE=on "$BASH" "$s" --skip golden 2>&1)" || rc=$?
[ $rc = 0 ] && [ -f "$tmp/scripts.args" ] && grep -q '^test: scripts  *pass' <<<"$out" \
  || fail "with quick in the groups a cached scripts pass was reused, so the docs group did not run (exit $rc, ran$(ran)): $out"

# record never looks up, a hit in the store or not: every part runs and is stored.
rc_reset; for p in golden bayan parity scripts repo runtime docs; do touch "$tmp/rc/hit-$p"; done
rc=0; out="$(BAYAN_RESULT_CACHE=record "$BASH" "$s" 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(ran)" = " golden bayan parity scripts repo runtime docs" ] || fail "record exited $rc, ran$(ran): $out"
! grep -q '^lookup ' "$tmp/rc.calls" || fail "record looked a part up: $(cat "$tmp/rc.calls")"
[ "$(grep -c '^store ' "$tmp/rc.calls")" = 7 ] || fail "record did not store every part: $(cat "$tmp/rc.calls")"

# --shard i/n: key, lookup and store see BAYAN_TEST_SHARD as the golden part does, so the env row's value is in the key (R4)
# and a shard's pass is never reused by a full run; without --shard they see none.
for sh in 2/5 ""; do
  rc_reset; rm -f "$tmp/rc.shard"
  rc=0; out="$(BAYAN_TEST_SHARD=9/9 BAYAN_RESULT_CACHE=on "$BASH" "$s" ${sh:+--shard "$sh"} 2>&1)" || rc=$?
  [ $rc = 0 ] || fail "on --shard '$sh' exited $rc: $out"
  [ "$(sort -u "$tmp/rc.shard")" = "$(printf 'key %s\nlookup %s\nstore %s' "${sh:-unset}" "${sh:-unset}" "${sh:-unset}")" ] \
    || fail "on --shard '$sh': the result cache saw BAYAN_TEST_SHARD as $(sort -u "$tmp/rc.shard" | tr '\n' ' ')"
done

# With on and record a part sees a new empty BAYAN_CACHE in the run's log directory, never the caller's and another per run
# (R6), and of the caller's variables only the env, env-file and env-out rows of the lists, each with the caller's value (R4); off leaves the
# environment as it was. L071: one row per clause, the part's `env` dumped to $tmp/l071.env.<n> (n counts the runs). The caller
# sets every env row (its own value, or l071-<name> when unset) but BAYAN_TEST_SHARD, which test.sh drops before any part unless
# --shard sets it for golden only, and LEAK, which no row names. A copy of test.sh beside a copy of the lists without the HOME
# row shows HOME arrives only through its row.
mkdir -p "$tmp/seeded"; touch "$tmp/seeded/prog"
printf '#!/bin/sh\nn=$(ls "%s"/l071.env.* 2>/dev/null | wc -l | tr -d " ")\nenv > "%s/l071.env.$((n + 1))"\nls -A "$BAYAN_CACHE" | wc -l | tr -d " " > "%s/l071.n.$((n + 1))"\n' \
  "$tmp" "$tmp" "$tmp" > "$tmp/runtime"; chmod +x "$tmp/runtime"
[ -n "${HOME:-}" ] || fail "L071: HOME is not set in the caller, so its row cannot be shown"
rows_env="$(awk -F '\t' '$1 == "env" || $1 == "env-file" || $1 == "env-out" { printf "%s ", $2 }' "$root/scripts/selfhost/result-cache.tsv")"
case " $rows_env" in (*" BAYAN_TEST_SHARD_MAP "*) ;; (*) false ;; esac && case " $rows_env" in (*" BAYAN_TEST_TIMINGS "*) ;; (*) false ;; esac \
  || fail "L071: BAYAN_TEST_SHARD_MAP and BAYAN_TEST_TIMINGS are not env-file and env-out rows of scripts/selfhost/result-cache.tsv"
case " $rows_env" in (*" HOME "*) ;; (*) false ;; esac || fail "L071: HOME is not an env row of scripts/selfhost/result-cache.tsv"
set_env=(LEAK=1); for v in $rows_env; do
  [ "$v" != BAYAN_TEST_SHARD ] || continue
  set_env+=("$v=${!v-l071-$v}")
done
names() { sed -n 's/^\([A-Za-z_][A-Za-z0-9_]*\)=.*/\1/p' "$1"; }
for v in on record off; do
  rc_reset; rm -f "$tmp"/l071.*
  for n in 1 2; do
    rc=0; out="$(env "${set_env[@]}" BAYAN_CACHE="$tmp/seeded" BAYAN_RESULT_CACHE=$v "$BASH" "$s" --only runtime 2>&1)" || rc=$?
    [ $rc = 0 ] && [ -f "$tmp/l071.env.$n" ] || fail "$v --only runtime run $n exited $rc: $out"
    [ $v != off ] || break
  done
  e="$tmp/l071.env.1"
  if [ $v = off ]; then
    grep -qxF "BAYAN_CACHE=$tmp/seeded" "$e" && grep -qx 'LEAK=1' "$e" || fail "off changed the part's environment"
  else
    for clause in unlisted rows cache; do
      case $clause in
        (unlisted) for x in $(names "$e"); do
            case " $rows_env BAYAN_CACHE PWD SHLVL _ OLDPWD " in (*" $x "*) ;; (*) fail "L071 $v unlisted: the part got $x, which no env row names" ;; esac
          done
          ! grep -q '^LEAK=' "$e" || fail "L071 $v unlisted: the caller's LEAK reached the part" ;;
        (rows) for kv in "${set_env[@]}"; do
            [ "${kv%%=*}" != LEAK ] || continue
            grep -qxF "$kv" "$e" || fail "L071 $v rows: the env row ${kv%%=*} set by the caller is not ${kv#*=} in the part"
          done ;;
        (cache) c1="$(sed -n 's/^BAYAN_CACHE=//p' "$e")"; c2="$(sed -n 's/^BAYAN_CACHE=//p' "$tmp/l071.env.2")"
          case "$c1" in "$root"/tmp/test.*/bayan-cache) ;; (*) fail "L071 $v cache: BAYAN_CACHE=$c1 is not in the run's log directory" ;; esac
          [ "$c1" != "$c2" ] && [ "$(cat "$tmp/l071.n.1")" = 0 ] && [ "$(cat "$tmp/l071.n.2")" = 0 ] \
            || fail "L071 $v cache: two runs' BAYAN_CACHE are $c1 and $c2, holding $(cat "$tmp/l071.n.1") and $(cat "$tmp/l071.n.2") entries" ;;
      esac
    done
  fi
  [ $v != on ] || [ "$(grep '^lookup ' "$tmp/rc.calls" | sort -u)" = "lookup runtime $root" ] \
    || fail "on --only runtime looked up other than the asked part: $(cat "$tmp/rc.calls")"
done
# home: the copy's lists with and without the HOME row; HOME reaches the part with it, not without.
mkdir -p "$tmp/l071/scripts/ci" "$tmp/l071/scripts/selfhost"
cp "$s" "$tmp/l071/scripts/test.sh"; cp "$root/scripts/ci/env.sh" "$tmp/l071/scripts/ci/"
for row in with without; do
  rc_reset; rm -f "$tmp"/l071.*
  if [ $row = with ]; then cp "$root/scripts/selfhost/result-cache.tsv" "$tmp/l071/scripts/selfhost/"
  else awk -F '\t' '!($1 == "env" && $2 == "HOME")' "$root/scripts/selfhost/result-cache.tsv" > "$tmp/l071/scripts/selfhost/result-cache.tsv"; fi
  rc=0; out="$(BAYAN_RESULT_CACHE=on "$BASH" "$tmp/l071/scripts/test.sh" --only runtime 2>&1)" || rc=$?
  [ $rc = 0 ] && [ -f "$tmp/l071.env.1" ] || fail "L071 home $row: the copy of test.sh exited $rc: $out"
  if [ $row = with ]; then grep -qxF "HOME=$HOME" "$tmp/l071.env.1" || fail "L071 home with: the HOME row did not pass the caller's HOME"
  else ! grep -q '^HOME=' "$tmp/l071.env.1" || fail "L071 home without: HOME reached the part with no HOME row"; fi
done
stub runtime 0
unset TEST_SH_RESULT_CACHE BAYAN_RESULT_CACHE_DIR

# Without BAYAN_EXE the driver is built before the key, so result-cache.byn runs under it rather than the key being
# unavailable; a driver that cannot be built makes the key unavailable with the build's reason.
cat > "$tmp/pinned" <<EOF
#!/bin/sh
[ ! -f "$tmp/nodriver" ] || exit 1
o=""; while [ \$# -gt 0 ]; do [ "\$1" = -o ] && o=\$2; shift; done
printf '#!/bin/sh\necho "\$*" >> "%s/drv.calls"\n[ "\$1 \$4" != "run key" ] || echo "key: 0123abcd"\n' "$tmp" > "\$o"; chmod +x "\$o"
EOF
chmod +x "$tmp/pinned"
rm -f "$tmp/drv.calls" "$tmp/runtime.args"
rc=0; out="$(PINNED_BAYAN="$tmp/pinned" BAYAN_RESULT_CACHE=record BAYAN_RESULT_CACHE_DIR="$tmp/store" "$BASH" "$s" --only runtime 2>&1)" || rc=$?
[ $rc = 0 ] || fail "record without BAYAN_EXE exited $rc: $out"
! grep -q 'key unavailable' <<<"$out" || fail "record without BAYAN_EXE had no key: $out"
grep -qx "run tools/selfhost/result-cache.byn -- key $root" "$tmp/drv.calls" || fail "the built driver did not compute the key: $(cat "$tmp/drv.calls" 2>&1)"
touch "$tmp/nodriver"
rc=0; out="$(PINNED_BAYAN="$tmp/pinned" BAYAN_RESULT_CACHE=record BAYAN_RESULT_CACHE_DIR="$tmp/store" "$BASH" "$s" --only runtime 2>&1)" || rc=$?
logs="$(sed -n 's#.*log: \(.*\)/driver\.log.*#\1#p' <<<"$out" | head -n 1)"; case "$logs" in "$root"/tmp/test.*) rm -rf "$logs" ;; esac
[ $rc = 0 ] && [ -f "$tmp/runtime.args" ] || fail "record with no driver did not run the runtime part (exit $rc): $out"
grep -q '^result cache: key unavailable: building src/driver failed; log: ' <<<"$out" || fail "record with no driver does not say why: $out"
rm -f "$tmp/nodriver"

# Plan 062 item 1.1: the unstubbed bayan part sets BAYAN_VERIFY_OWNERSHIP=1 on every src/, lib/std/, and fuzz test block.
printf '#!/bin/sh\necho "verify=${BAYAN_VERIFY_OWNERSHIP:-} $*" >> "%s/bayan-verify.calls"\nexit 0\n' "$tmp" > "$tmp/bayan-verify"
chmod +x "$tmp/bayan-verify"
rm -f "$tmp/bayan-verify.calls"
rc=0; out="$(TEST_SH_NO_ZIG=1 BAYAN_EXE="$tmp/bayan-verify" env -u TEST_SH_BAYAN -u BAYAN_VERIFY_OWNERSHIP "$BASH" "$s" --only bayan 2>&1)" || rc=$?
[ $rc = 0 ] || fail "unstubbed bayan part with verify stub exited $rc: $out"
[ -s "$tmp/bayan-verify.calls" ] || fail "unstubbed bayan part recorded no driver calls"
grep -q '^verify=1 test --package src src/' "$tmp/bayan-verify.calls" || fail "bayan part missing BAYAN_VERIFY_OWNERSHIP=1 for src/: $(cat "$tmp/bayan-verify.calls")"
grep -q '^verify=1 test lib/std/' "$tmp/bayan-verify.calls" || fail "bayan part missing BAYAN_VERIFY_OWNERSHIP=1 for lib/std/: $(cat "$tmp/bayan-verify.calls")"
grep -q '^verify=1 test tools/fuzz/region-gen\.byn$' "$tmp/bayan-verify.calls" || fail "bayan part missing BAYAN_VERIFY_OWNERSHIP=1 for region-gen.byn: $(cat "$tmp/bayan-verify.calls")"
! grep -qv '^verify=1 ' "$tmp/bayan-verify.calls" || fail "bayan part called driver without BAYAN_VERIFY_OWNERSHIP=1: $(cat "$tmp/bayan-verify.calls")"

# Comma-separated --only runs only the listed parts in canonical order, and rejects unknown tokens.
rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --only scripts,bayan 2>&1)" || rc=$?
[ $rc = 0 ] && [ "$(ran)" = " bayan scripts" ] || fail "comma --only scripts,bayan: rc=$rc ran=$(ran) out=$out"
rc=0; out="$("$BASH" "$s" --only scripts,bogus 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "unknown part 'bogus'" <<<"$out" || fail "comma --only invalid token: rc=$rc out=$out"

# --parallel-parts overlaps golden with other parts, keeps canonical units.tsv order (golden first), and propagates golden failure.
rm -f "$tmp"/*.args
rc=0; out="$(BAYAN_TEST_KEEP_UNITS=1 "$BASH" "$s" --jobs 4 --parallel-parts --only golden,runtime 2>&1)" || rc=$?
ulogs="$(sed -n 's/^test: units kept in //p' <<<"$out" | tail -n 1)"
[ $rc = 0 ] && [ -n "$ulogs" ] && [ -f "$ulogs/units.tsv" ] || fail "--parallel-parts pass: rc=$rc out=$out"
[ "$(awk -F '\t' '{ printf "%s ", $1 }' "$ulogs/units.tsv")" = "golden bayan parity scripts repo runtime docs " ] \
  || fail "--parallel-parts units.tsv order: $(cat "$ulogs/units.tsv")"
case "$ulogs" in "$root"/tmp/test.*) rm -rf "$ulogs" ;; esac
stub golden 1; rm -f "$tmp"/*.args
rc=0; out="$("$BASH" "$s" --jobs 4 --parallel-parts --only golden,runtime 2>&1)" || rc=$?
[ $rc = 1 ] && grep -q '^test: FAILED golden$' <<<"$out" || fail "--parallel-parts golden failure: rc=$rc out=$out"
stub golden 0

# --golden-opt validates values and passes BAYAN_GOLDEN_PROGRAM_BUILD to unstubbed golden_run.
rc=0; out="$("$BASH" "$s" --golden-opt bogus --only runtime 2>&1)" || rc=$?
[ $rc = 2 ] && grep -q "must be debug, safe or fast" <<<"$out" || fail "--golden-opt invalid: rc=$rc out=$out"
printf '#!/bin/sh\necho "gpb=${BAYAN_GOLDEN_PROGRAM_BUILD:-} $*" >> "%s/golden-opt.calls"\nexit 0\n' "$tmp" > "$tmp/golden-opt"
chmod +x "$tmp/golden-opt"
rm -f "$tmp/golden-opt.calls"
rc=0; out="$(TEST_SH_NO_ZIG=1 BAYAN_EXE="$tmp/golden-opt" env -u TEST_SH_GOLDEN -u BAYAN_GOLDEN_PROGRAM_BUILD "$BASH" "$s" --golden-opt safe --only golden 2>&1)" || rc=$?
[ $rc = 0 ] && grep -q '^gpb=--mode safe --split-c test tests/cases ' "$tmp/golden-opt.calls" \
  || fail "--golden-opt safe: rc=$rc calls=$(cat "$tmp/golden-opt.calls" 2>&1) out=$out"

# --no-slow sets fast group instead of unix when SCRIPT_TESTS_GROUPS is unset.
rc=0; out="$(env -u SCRIPT_TESTS_GROUPS "$BASH" "$s" --no-slow --only runtime 2>&1)" || rc=$?
[ $rc = 0 ] || fail "--no-slow exited $rc: $out"

echo "test.test: all passed"

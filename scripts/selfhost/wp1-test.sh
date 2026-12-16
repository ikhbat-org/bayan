#!/bin/bash
# wp1-test.sh — run a branch's tests on the Windows host wp1 and record what ran (preflight.sh reads the record).
#   bash scripts/selfhost/wp1-test.sh chore/worker-012-t17 golden
# Bundles <branch> into tmp/wp1/<short sha>.bundle, copies it to wp1:/C:/home/code/extrode.com/bayan/tmp/ (scp), and over ssh
# clones it there into tmp/<short sha> (replacing the one an earlier run made) and runs, under Git Bash (WIN_BASH, default C:\home\apps\Git\bin\bash.exe),
# `bash scripts/bootstrap-build.sh` then `bash scripts/test.sh --only <part>` with BAYAN_EXE set to the stage-1 binary bootstrap-build printed
# and PINNED_BAYAN_REF=HEAD (the one-branch clone has no local dev for scripts/pinned-bayan.sh; CI sets the same).
# <part> is a scripts/test.sh part: golden, bayan, parity, scripts or runtime (anything else exits 2), or script:<path> with
# any arguments after it (scripts/release/preflight.sh): `bash <path> <arg>...` runs in place of scripts/test.sh, with the same
# BAYAN_EXE, and passes on its exit code alone (no `test: all passed` line; WIN_THREADS does not apply). The path is a .sh under
# scripts/ and each argument is letters, digits and ._/=:- only, as both go inside PowerShell and bash quotes.
# The remote checks the clone's HEAD is the sha resolved here, else exit 4 (the branch moved before the bundle was made).
# Writes tmp/wp1/<sha>.out (tmp/wp1/<sha>.script.out for a script: part): branch, sha, part (on the `filter:` line scripts/selfhost/preflight.sh reads) and the remote command, then the run's output, then `exit <code>`.
# BAYAN_RESULT_CACHE=off|on|record (spec 020 T16, R25; default off, anything else exits 2) decides the pass cache, and is passed to the remote
# scripts/test.sh (a sampled rerun gets off). The release gates export off, so they take no cached result and record none (R13). With on or
# record, wp1 first clones, builds and prints the whole-suite `key` of tools/selfhost/result-cache.byn (the wp1 fingerprint with R5's content
# digests of zig, the C compiler, their roots and BAYAN_EXE, the OS build and the allow-listed environment), run by the bootstrap-built
# binary; a host that cannot print it says why, neither reuses nor records (R12), and runs as off does. Then the tree's cache file is read.
# A pass is cached in tmp/wp1/cache/<tree hash>-<part hash>.out (the commit's tree, so an identical tree on another commit hits too), as
# wp1-cache: 1, tree, part, key, recorded (UTC date), the run's record and a closing sha256 line. With on, a later run of the same tree, part
# and key copies it to tmp/wp1/<sha>.out under a `cached:` line naming the recorded date, prints which cached result it used, and does not
# start the tests. A file that fails its checksum or does not parse is deleted and counts as a miss (R17); one of another key is a miss. Only
# a pass is cached (R9). A hit whose sha256(commit + part) is in the first 5% of the range (R16, Q1291 (b); scripts/test.sh applies the same
# rule) is run anyway with no reuse on wp1: a rerun whose tests report a failure (`test: FAILED`) prints `SOUNDNESS:` and the `bar` row, deletes the file and fails; one that never reached the tests (ssh drop, build failure) prints an error, keeps the file and fails.
# A test.sh part also copies that record to tmp/wp1/<sha>.<part>.out, so a later part on the same commit (which rewrites <sha>.out)
# never loses an earlier part's failure (Q1322 on wlt1, 2026-12-06: a failed bayan part's output was overwritten by scripts, then golden).
# Exits with the run's code, or 1 when the output lacks scripts/test.sh's `test: all passed` line.
# WIN_HOST (default wp1) is the Windows host: the ssh/scp target, and tmp/<host>/ for the bundle, the record and the cache, so two hosts
# run at once without sharing a file (preflight.sh reads tmp/wp1). On wlt1 the remote command first puts zig on PATH.
# WIN_THREADS=N adds `--jobs N` to scripts/test.sh. BAYAN_TEST_TIME_SCALE (default 3) is passed through.
# BAYAN_TEST_TIMEOUT_MS (default 300000, the limit ci.yml gives each golden case and test block) is passed through; under the runner's
# own 60 s default the L023 block (31 s alone on wlt1) timed out in a full bayan part there (2026-11-28). A non-default value is part
# of the cache key.
# WIN_TRX is dropped: scripts/test.sh writes no trx.
# WIN_PERF_SCHEME (default: wlt1's Performance plan ae098e76-5b05-4954-be35-3c535b591fce, none on other hosts) is the power plan
# the host runs under while a run is in flight; it idles on WIN_IDLE_SCHEME (default SCHEME_BALANCED). Each run holds
# <main checkout>/tmp/<host>/perf-holders/<pid> (shared by all worktrees); the last run to finish switches the host back (holders
# with a dead pid or older than 12 h are dropped). Empty: no switch.
# WIN_CC sets CC for the remote run (e.g. 'zig cc'); unset, the remote run unsets CC, since wp1's user environment points CC at a
# removed tdm-gcc (2026-11-18), and bootstrap-build.sh then picks cc or zig.
set -u
[ $# -ge 2 ] || { echo "usage: wp1-test.sh <branch> <part>"; echo "       wp1-test.sh <branch> script:<path> [<arg>...]"; exit 2; }
BR=$1; FILT=$2; shift 2; H=${WIN_HOST:-wp1}; WB=${WIN_BASH:-'C:\home\apps\Git\bin\bash.exe'}
case $H in ''|*[!A-Za-z0-9_-]*) echo "wp1-test: bad WIN_HOST $H"; exit 2;; esac
case ${WIN_THREADS-1} in ''|*[!0-9]*|0) echo "wp1-test: bad WIN_THREADS ${WIN_THREADS-} (a positive integer)"; exit 2;; esac
RUN=""
case $FILT in
  golden|bayan|parity|scripts|repo|runtime) [ $# = 0 ] || { echo "wp1-test: arguments follow only a script:<path> part"; exit 2; } ;;
  script:scripts/*.sh) RUN=${FILT#script:}
    case $RUN in *[!A-Za-z0-9._/-]*|*..*) echo "wp1-test: bad script path $RUN (a .sh under scripts/)"; exit 2;; esac
    for a in "$@"; do case $a in ''|*[!A-Za-z0-9._/=:-]*) echo "wp1-test: bad script argument '$a' (letters, digits and ._/=:- only)"; exit 2;; esac; done
    [ $# = 0 ] || { FILT="$FILT $*"; RUN="$RUN $*"; } ;;
  *) echo "wp1-test: bad part $FILT (golden, bayan, parity, scripts, repo, runtime)"; exit 2;;
esac
TMO=${BAYAN_TEST_TIMEOUT_MS:-300000}
case $TMO in *[!0-9]*) echo "wp1-test: bad BAYAN_TEST_TIMEOUT_MS $TMO (milliseconds)"; exit 2;; esac
MODE=${BAYAN_RESULT_CACHE:-off}
case $MODE in off|on|record) ;; *) echo "wp1-test: BAYAN_RESULT_CACHE must be off, on or record, got '$MODE'"; exit 2;; esac
KEY=$FILT; [ "$TMO" = 300000 ] || KEY="$FILT timeout $TMO"
PERF=${WIN_PERF_SCHEME-}; [ -n "${WIN_PERF_SCHEME+x}" ] || { [ "$H" != wlt1 ] || PERF=ae098e76-5b05-4954-be35-3c535b591fce; }
IDLE=${WIN_IDLE_SCHEME:-SCHEME_BALANCED}
for x in "$PERF" "$IDLE"; do case $x in *[!A-Za-z0-9_-]*) echo "wp1-test: bad power scheme $x"; exit 2;; esac; done
SHA=$(git rev-parse --verify -q "$BR^{commit}") || { echo "wp1-test: no branch $BR"; exit 2; }
S=${SHA:0:8}; R=C:/home/code/extrode.com/bayan/tmp; OUT=tmp/$H/$SHA.out
# a script: run keeps its own record, so it never replaces the test.sh record scripts/selfhost/preflight.sh reads
[ -z "$RUN" ] || OUT=tmp/$H/$SHA.script.out
# each test.sh part also keeps tmp/<host>/<sha>.<part>.out, which a later part on the same commit never replaces
PART=$OUT; [ -n "$RUN" ] || PART=tmp/$H/$SHA.$FILT.out
mkdir -p "tmp/$H/cache"
TREE=$(git rev-parse "$SHA^{tree}"); CACHE=tmp/$H/cache/$TREE-$(printf '%s' "$KEY" | shasum | cut -c1-16).out
sha256_of() { if command -v sha256sum >/dev/null 2>&1; then sha256sum; else shasum -a 256; fi | cut -d ' ' -f 1; }
# in_sample <sha256 hex>: the first 8 hex digits times 20 under 2^32, the first 5% of the range (scripts/test.sh in_sample)
in_sample() { [ $((16#${1:0:8} * 20)) -lt 4294967296 ]; }
# cache_lookup <key>: 0 and CDATE set when the cache file is intact and of this key; 1 for no file or another key; an altered or
# unparsable file is deleted first (R17)
cache_lookup() {
  [ -f "$CACHE" ] || return 1
  local last
  last=$(tail -n 1 "$CACHE")
  if [ "$last" != "checksum: $(sed '$d' "$CACHE" | sha256_of)" ] || [ "$(sed -n 1p "$CACHE")" != "wp1-cache: 1" ] \
     || [ "$(sed -n 2p "$CACHE")" != "tree: $TREE" ] || [ "$(sed -n 3p "$CACHE")" != "part: $KEY" ] \
     || [ -z "$(sed -n '4s/^key: [0-9a-f]\{64\}$/&/p' "$CACHE")" ] || [ -z "$(sed -n '5s/^recorded: [0-9TZ:-]\{20\}$/&/p' "$CACHE")" ] \
     || [ "$(sed '$d' "$CACHE" | tail -n 1)" != "exit 0" ]; then
    rm -f "$CACHE"; echo "wp1-test: cache file $CACHE is altered or unreadable; deleted, counted as a miss"; return 1
  fi
  [ "$(sed -n 4p "$CACHE")" = "key: $1" ] || return 1
  CDATE=$(sed -n '5s/^recorded: //p' "$CACHE")
}
cache_write() {
  local t="$CACHE.new.$$"
  { printf 'wp1-cache: 1\ntree: %s\npart: %s\nkey: %s\nrecorded: %s\n' "$TREE" "$KEY" "$1" "$(date -u +%Y-%m-%dT%H:%M:%SZ)"; cat "$OUT"; } > "$t"
  printf 'checksum: %s\n' "$(sha256_of < "$t")" >> "$t"; mv "$t" "$CACHE"
}
git bundle create "tmp/$H/$S.bundle" "$BR" > /dev/null 2>&1 || { echo "wp1-test: git bundle create failed for $BR"; exit 1; }
# wp1's ssh shell is PowerShell (scripts/cleanup/021-ci-q747-scratch.sh); written for 5.1 too (no &&). A re-run for the same sha
# replaces tmp/<short sha> only when tmp/<short sha>.wp1-test, written before the clone, says this script made it; else exit 3
PRE=""; [ "$H" != wlt1 ] || PRE="\$env:PATH = 'C:\\home\\lang\\zig\\zig-x86_64-windows-0.17.0;' + \$env:PATH; "
CCX="unset CC; "
if [ -n "${WIN_CC:-}" ]; then
  case $WIN_CC in *[!A-Za-z0-9\ ._:/-]*) echo "wp1-test: bad WIN_CC $WIN_CC"; exit 2;; esac
  CCX="export CC=''$WIN_CC''; "
fi
XTRA=""; [ -z "${WIN_THREADS:-}" ] || XTRA=" --jobs $WIN_THREADS"
TST="scripts/test.sh --only $FILT$XTRA"; [ -z "$RUN" ] || TST=$RUN
RM=$MODE
CLONE="if (Test-Path '$S') { if (-not (Test-Path '$S.wp1-test')) { Write-Output 'wp1-test: $R/$S exists and wp1-test.sh did not create it'; exit 3 }; Remove-Item -Recurse -Force '$S' }; \
New-Item -ItemType File -Force '$S.wp1-test' | Out-Null; git clone -q -b $BR $S.bundle $S; if (\$LASTEXITCODE) { exit \$LASTEXITCODE }; \
Set-Location '$S'; if ((git rev-parse HEAD) -ne '$SHA') { Write-Output 'wp1-test: $BR moved after $SHA was resolved; the clone is not $SHA'; exit 4 }; "
ENVC="\$env:BAYAN_TEST_TIME_SCALE = '${BAYAN_TEST_TIME_SCALE:-3}'; \$env:BAYAN_TEST_TIMEOUT_MS = '$TMO'; "
CMD="$PRE""Set-Location '$R'; $CLONE$ENVC& '$WB' -c '${CCX}export PINNED_BAYAN_REF=HEAD; export BAYAN_RESULT_CACHE=$RM; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; BAYAN_EXE=\$exe bash $TST'; exit \$LASTEXITCODE"
# the probe: the same clone and build, then the run's key (no quotes inside: PowerShell 5.1 strips them from a native argument)
PCMD="$PRE""Set-Location '$R'; $CLONE$ENVC& '$WB' -c '${CCX}export PINNED_BAYAN_REF=HEAD; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; echo wp1-test-exe: \$exe; BAYAN_EXE=\$exe \$exe run tools/selfhost/result-cache.byn -- key \$PWD'; exit \$LASTEXITCODE"
printf 'branch: %s\nsha: %s\nfilter: %s\ncommand: ssh %s "%s"\n' "$BR" "$SHA" "$FILT" "$H" "$CMD" > "$OUT"
scp -q "tmp/$H/$S.bundle" "$H:/$R/" >> "$OUT" 2>&1; rc=$?
# Holders live in the main checkout's tmp/ (shared by every worktree, as the host is); one older than 12 h or with a dead pid is
# dropped. A holder that appears while the switch back is in flight sends Performance again.
HD="$(git worktree list --porcelain | sed -n "1s/^worktree //p")/tmp/$H/perf-holders"
held() { local p n=0; for p in "$HD"/*; do [ -e "$p" ] || continue
    if ! kill -0 "${p##*/}" 2>/dev/null || [ -n "$(find "$p" -mmin +720 2>/dev/null)" ]; then rm -f "$p"; else n=1; fi; done; [ $n = 1 ]; }
perf_off() { rm -f "$HD/$$"; held && return 0; ssh "$H" "powercfg /setactive $IDLE" > /dev/null 2>&1 || true
  ! held || ssh "$H" "powercfg /setactive $PERF" > /dev/null 2>&1 || true; }
if [ $rc = 0 ] && [ -n "$PERF" ]; then mkdir -p "$HD"; : > "$HD/$$"; trap perf_off EXIT; ssh "$H" "powercfg /setactive $PERF" > /dev/null 2>&1 || true; fi
CK=""; samp=0
if [ $rc = 0 ] && [ $MODE != off ]; then
  PROBE="tmp/$H/$S.probe"
  ssh "$H" "$PCMD" 2>&1 | tr -d '\r' > "$PROBE"
  CK=$(sed -n 's/^key: \([0-9a-f]\{64\}\)$/\1/p' "$PROBE" | head -n 1)
  if [ -z "$CK" ]; then
    why=$(grep '^result cache: key unavailable: ' "$PROBE" | head -n 1); why=${why#result cache: key unavailable: }
    echo "wp1-test: result cache unavailable on $H: ${why:-no key in the probe output ($PROBE)}; no lookup, nothing recorded"
  else
    echo "result cache key: $CK" >> "$OUT"
    if [ $MODE = on ] && cache_lookup "$CK"; then
      if in_sample "$(printf '%s' "$SHA$FILT" | sha256_of)"; then
        samp=1; RM=off; echo "wp1-test: a cached pass of this tree, part and key (recorded $CDATE) is in the 5% sample (R16); running it with no reuse"
      else
        { echo "cached: $CACHE recorded $CDATE"; sed '1,5d;$d' "$CACHE"; } > "$OUT"
        [ "$PART" = "$OUT" ] || cp "$OUT" "$PART"
        echo "wp1-test: tree $TREE with this part already passed under key ${CK:0:12}; reusing the cached result $CACHE (run for $(sed -n 's/^sha: //p' "$CACHE" | head -1), recorded $CDATE), the $H tests not started"
        tail -2 "$OUT"; exit 0
      fi
    fi
    # the probe's clone and binary serve the run when the binary's path is plain; else the run clones and builds again
    EXE=$(sed -n 's/^wp1-test-exe: //p' "$PROBE" | tail -n 1)
    case $EXE in
      ''|*[!A-Za-z0-9._/:-]*) CMD="$PRE""Set-Location '$R'; $CLONE$ENVC& '$WB' -c '${CCX}export PINNED_BAYAN_REF=HEAD; export BAYAN_RESULT_CACHE=$RM; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; BAYAN_EXE=\$exe bash $TST'; exit \$LASTEXITCODE" ;;
      *) CMD="$PRE""Set-Location '$R'; Set-Location '$S'; $ENVC& '$WB' -c '${CCX}export PINNED_BAYAN_REF=HEAD; export BAYAN_RESULT_CACHE=$RM; BAYAN_EXE=$EXE bash $TST'; exit \$LASTEXITCODE" ;;
    esac
    printf 'command: ssh %s "%s"\n' "$H" "$CMD" >> "$OUT"
  fi
fi
[ $rc = 0 ] && { ssh "$H" "$CMD" >> "$OUT" 2>&1; rc=$?; }
echo "exit $rc" >> "$OUT"
[ "$PART" = "$OUT" ] || cp "$OUT" "$PART"
tail -4 "$OUT"
[ $rc = 0 ] || [ "$PART" = "$OUT" ] || echo "wp1-test: full record $PART"
sound() { [ $samp = 1 ] || return 0; rm -f "$CACHE"
  echo "SOUNDNESS: $FILT: the cached pass of tree $TREE (recorded $CDATE) was rerun as the sample and did not pass (R16); its file is deleted"
  printf 'bar\t%s\t%s\n' "$FILT" "rerun as the wp1 offload cache's sample, it did not pass under the key of its cached pass"; }
# only a run that reached the tests and reported `test: FAILED` is a soundness failure; ssh 255 or a build failure keeps the cache file
if [ $rc != 0 ]; then
  if grep -q '^test: FAILED' "$OUT"; then sound; else [ $samp != 1 ] || echo "wp1-test: the sampled rerun of $FILT did not reach the tests (exit $rc); the cached pass is kept"; fi
  exit $rc
fi
[ -n "$RUN" ] || grep -qx 'test: all passed' "$OUT" || { sound; echo "wp1-test: the run did not report 'test: all passed' ($OUT)"; exit 1; }
[ -z "$CK" ] || cache_write "$CK"

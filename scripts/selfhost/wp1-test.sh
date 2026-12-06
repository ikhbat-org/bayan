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
# A test.sh part also copies that record to tmp/wp1/<sha>.<part>.out, so a later part on the same commit (which rewrites <sha>.out)
# never loses an earlier part's failure (Q1322 on wlt1, 2026-12-06: a failed bayan part's output was overwritten by scripts, then golden).
# A pass is cached in tmp/wp1/cache/<tree hash>-<part hash>.out (the commit's tree, so an identical tree on another commit hits too): a later
# run of the same tree and part copies it to tmp/wp1/<sha>.out under a `cached:` line, prints which cached result it used, and does not touch wp1.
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
if [ -f "$CACHE" ]; then
  { echo "cached: $CACHE"; cat "$CACHE"; } > "$OUT"
  [ "$PART" = "$OUT" ] || cp "$OUT" "$PART"
  echo "wp1-test: tree $TREE with this part already passed; reusing the cached result $CACHE (run for $(sed -n 's/^sha: //p' "$CACHE" | head -1)), $H not run"
  tail -2 "$CACHE"; exit 0
fi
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
CMD="$PRE""Set-Location '$R'; if (Test-Path '$S') { if (-not (Test-Path '$S.wp1-test')) { Write-Output 'wp1-test: $R/$S exists and wp1-test.sh did not create it'; exit 3 }; Remove-Item -Recurse -Force '$S' }; \
New-Item -ItemType File -Force '$S.wp1-test' | Out-Null; git clone -q -b $BR $S.bundle $S; if (\$LASTEXITCODE) { exit \$LASTEXITCODE }; \
Set-Location '$S'; if ((git rev-parse HEAD) -ne '$SHA') { Write-Output 'wp1-test: $BR moved after $SHA was resolved; the clone is not $SHA'; exit 4 }; \$env:BAYAN_TEST_TIME_SCALE = '${BAYAN_TEST_TIME_SCALE:-3}'; \$env:BAYAN_TEST_TIMEOUT_MS = '$TMO'; & '$WB' -c '${CCX}export PINNED_BAYAN_REF=HEAD; exe=\$(bash scripts/bootstrap-build.sh) || exit 1; BAYAN_EXE=\$exe bash $TST'; exit \$LASTEXITCODE"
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
[ $rc = 0 ] && { ssh "$H" "$CMD" >> "$OUT" 2>&1; rc=$?; }
echo "exit $rc" >> "$OUT"
[ "$PART" = "$OUT" ] || cp "$OUT" "$PART"
tail -4 "$OUT"
[ $rc = 0 ] || [ "$PART" = "$OUT" ] || echo "wp1-test: full record $PART"
[ $rc = 0 ] || exit $rc
[ -n "$RUN" ] || grep -qx 'test: all passed' "$OUT" || { echo "wp1-test: the run did not report 'test: all passed' ($OUT)"; exit 1; }
cp "$OUT" "$CACHE"

#!/usr/bin/env bash
# what: wlt1 leftovers of the 2026-12-14 session (0.5.5 Windows repro of two run/ cases).
#   Written 2026-12-14. Runs from mb1; the body runs in wlt1's Windows PowerShell through ssh.
#   Loose files in C:\home\code\ikhbat.org: compiler.tar, wlt1-repro.ps1, wlt1-mutex.ps1, async-mutex-cancel-waiting.byn.
#   --release-clone adds the clone C:\home\code\ikhbat.org\bayan-rel055w (the 0.5.5 repro clone): pass it only after
#   v0.5.5 is tagged. The clone is refused unless it has its own .git and is its own git top level, and refused when
#   git fails there or reports uncommitted changes, commits (any ref, a detached HEAD or the reflog) on no remote, or
#   stashes.
#   A loose name that is not a file is refused.
#   A missing path prints skip.
#   --pushed SHA: commits reachable from SHA count as pushed (bayan-rel055w has no remote; its HEAD da5ebfb8b is on
#   origin's chore/release-0.5.5). SHA is the full 40 digits and must be on an origin/* branch of this repo's local refs, else exit 2.
# usage: bash scripts/cleanup/session-2026-12-14-wlt1.sh [--execute|-e] [--release-clone [--pushed SHA]] [--host wlt1]
#   Dry run by default. Exit 1 when --execute was passed and a step failed or was refused, or ssh failed.
#   Test-only: SESSION1214W_SSH names the command used in place of ssh; SESSION1214W_DIR replaces the remote directory;
#   SESSION1214W_REPO replaces the repo --pushed is checked in.
set -euo pipefail

execute=0; clone=0; host=wlt1; pushed=
while [ $# -gt 0 ]; do
  case "$1" in
    --execute|-e) execute=1; shift ;;
    --release-clone) clone=1; shift ;;
    --pushed) [ $# -ge 2 ] || { echo "--pushed needs a sha"; exit 2; }; pushed=$2; shift 2 ;;
    --host) [ $# -ge 2 ] || { echo "--host needs a value"; exit 2; }
      case "$2" in -*) echo "refuse: --host must not start with -"; exit 2 ;; esac
      host=$2; shift 2 ;;
    *) printf 'unknown flag: %s\n' "$1"; exit 2 ;;
  esac
done

if [ -n "$pushed" ]; then
  case "$pushed" in *[!0-9a-f]*|'') echo "refuse: --pushed must be a hex sha"; exit 2 ;; esac
  [ ${#pushed} = 40 ] || { echo "refuse: --pushed needs the full 40-digit sha"; exit 2; }
  repo=${SESSION1214W_REPO:-$(cd "$(dirname "$0")/../.." && pwd -P)}
  on=$(git -C "$repo" branch -r --contains "$pushed" 2>/dev/null | grep -c '^ *origin/' || true)
  [ "$on" -gt 0 ] || { echo "refuse: $pushed is on no origin/* branch here (git fetch origin first)"; exit 2; }
fi

ssh_cmd=${SESSION1214W_SSH:-ssh}
d=${SESSION1214W_DIR:-'C:\home\code\ikhbat.org'}
logargs="'log','--all','--reflog','--not','--remotes','--oneline'"
[ -n "$pushed" ] && logargs="$logargs,'$pushed'"
clones="@()"
[ $clone = 1 ] && clones="@('bayan-rel055w')"

body="\$E=$execute; \$f=0; \$d='$d'
foreach (\$n in @('compiler.tar','wlt1-repro.ps1','wlt1-mutex.ps1','async-mutex-cancel-waiting.byn')) {
  \$p = Join-Path \$d \$n
  if (-not (Test-Path -LiteralPath \$p)) { \"skip:  \$p gone\"; continue }
  if (-not (Test-Path -LiteralPath \$p -PathType Leaf)) { \"refuse: \$p is not a file. Left alone.\"; \$f=1; continue }
  if (\$E -eq 1) {
    try { Remove-Item -LiteralPath \$p -Force -ErrorAction Stop } catch { \"failed: \$p\"; \$f=1; continue }
    \"removed \$p\"
  } else { \"would remove \$p\" }
}
foreach (\$n in $clones) {
  \$p = Join-Path \$d \$n
  if (-not (Test-Path -LiteralPath \$p)) { \"skip:  \$p gone\"; continue }
  if (-not (Test-Path -LiteralPath (Join-Path \$p '.git'))) { \"refuse: \$p has no .git. Left alone.\"; \$f=1; continue }
  \$top = git -C \$p rev-parse --show-toplevel 2>&1
  if (\$LASTEXITCODE -ne 0 -or (Resolve-Path -LiteralPath \$top).Path -ne (Resolve-Path -LiteralPath \$p).Path) {
    \"refuse: \$p is not its own git top level (\$top). Left alone.\"; \$f=1; continue }
  \$bad = ''
  foreach (\$a in @(@('status','--porcelain'), @($logargs), @('stash','list'))) {
    \$o = git -C \$p @a 2>&1
    if (\$LASTEXITCODE -ne 0) { \$bad = \"git \$a failed\"; break }
    if (\$o) { \$bad = \"git \$a is not empty\"; break }
  }
  if (\$bad) { \"refuse: \${p}: \$bad. Left alone.\"; \$f=1; continue }
  if (\$E -eq 1) {
    try { Remove-Item -LiteralPath \$p -Recurse -Force -ErrorAction Stop } catch { \"failed: \$p\"; \$f=1; continue }
    \"removed \$p\"
  } else { \"would remove \$p\" }
}
exit \$f"

set +e
"$ssh_cmd" -- "$host" "$body" 2>&1 | grep -v 'post-quantum\|store now\|pq.html'
rc=${PIPESTATUS[0]}
set -e
[ $clone = 1 ] || echo "clone bayan-rel055w kept; pass --release-clone after v0.5.5 is tagged"
[ $rc = 0 ] || echo "remote exit $rc: something was refused, failed, or $host was unreachable"
if [ $execute = 1 ] && [ $rc != 0 ]; then exit 1; fi
exit 0

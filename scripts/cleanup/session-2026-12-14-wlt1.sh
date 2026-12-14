#!/usr/bin/env bash
# what: wlt1 leftovers of the 2026-12-14 session (0.5.5 Windows repro of two run/ cases).
#   Written 2026-12-14. Runs from mb1; the body runs in wlt1's Windows PowerShell through ssh.
#   Loose files in C:\home\code\ikhbat.org: compiler.tar, wlt1-repro.ps1, wlt1-mutex.ps1, async-mutex-cancel-waiting.byn.
#   --release-clone adds the clone C:\home\code\ikhbat.org\bayan-rel055w (the 0.5.5 repro clone): pass it only after
#   v0.5.5 is tagged. The clone is refused when `git status --porcelain` in it prints anything or git fails there.
#   A missing path prints skip.
# usage: bash scripts/cleanup/session-2026-12-14-wlt1.sh [--execute|-e] [--release-clone] [--host wlt1]
#   Dry run by default. Exit 1 when --execute was passed and a step failed or was refused.
#   Test-only: SESSION1214W_SSH names the command used in place of ssh.
set -euo pipefail

execute=0; clone=0; host=wlt1
while [ $# -gt 0 ]; do
  case "$1" in
    --execute|-e) execute=1; shift ;;
    --release-clone) clone=1; shift ;;
    --host) [ $# -ge 2 ] || { echo "--host needs a value"; exit 2; }
      case "$2" in -*) echo "refuse: --host must not start with -"; exit 2 ;; esac
      host=$2; shift 2 ;;
    *) printf 'unknown flag: %s\n' "$1"; exit 2 ;;
  esac
done

ssh_cmd=${SESSION1214W_SSH:-ssh}
d='C:\home\code\ikhbat.org'
files="'$d\\compiler.tar','$d\\wlt1-repro.ps1','$d\\wlt1-mutex.ps1','$d\\async-mutex-cancel-waiting.byn'"
clones="@()"
[ $clone = 1 ] && clones="@('$d\\bayan-rel055w')"

body="\$E=$execute; \$f=0
foreach (\$p in @($files) + $clones) {
  if (-not (Test-Path -LiteralPath \$p)) { \"skip:  \$p gone\"; continue }
  if (Test-Path -LiteralPath (Join-Path \$p '.git')) {
    \$st = git -C \$p status --porcelain 2>&1
    if (\$LASTEXITCODE -ne 0) { \"refuse: \$p git status failed. Left alone.\"; \$f=1; continue }
    if (\$st) { \"refuse: \$p has uncommitted changes. Left alone.\"; \$f=1; continue }
  }
  if (\$E -eq 1) {
    try { Remove-Item -LiteralPath \$p -Recurse -Force -ErrorAction Stop; \"removed \$p\" } catch { \"failed: \$p\"; \$f=1 }
  } else { \"would remove \$p\" }
}
exit \$f"

set +e
"$ssh_cmd" -- "$host" "$body" 2>&1 | grep -v 'post-quantum\|store now\|pq.html'
rc=${PIPESTATUS[0]}
set -e
[ $clone = 1 ] || echo "clone C:\\home\\code\\ikhbat.org\\bayan-rel055w kept; pass --release-clone after v0.5.5 is tagged"
if [ $execute = 1 ] && [ $rc != 0 ]; then exit 1; fi
exit 0

#!/usr/bin/env bash
# what: wp1 leftovers of the 2026-12-14 session (0.5.5 release runs, LSan/nm/styleenv probes, writer briefs).
#   Written 2026-12-14. Runs from mb1; the body runs in wp1's Debian WSL through ssh.
#   Loose files only: bundles, probe scripts, logs and briefs this session copied to
#   /mnt/c/home/code/ikhbat.org/ and /home/sy/code/, plus /home/sy/rcstore.MjTq.
#   Test clones (bayan-v055, bayan-fallout, gspawn, ...) go through remote-test-clones.sh, which checks each
#   clone is idle and unused first; the command is printed at the end. bayan-v055 is the 0.5.5 release clone:
#   remove it only after v0.5.5 is tagged.
#   A file is refused when a git repo above it tracks it or git cannot answer; one a process has open (cwd or fd,
#   read from /proc) is kept; a missing file prints skip.
# usage: bash scripts/cleanup/session-2026-12-14-wp1.sh [--execute|-e] [--host wp1]
#   Dry run by default. Exit 1 when --execute was passed and a step was refused.
set -euo pipefail

execute=0; host=wp1
while [ $# -gt 0 ]; do
  case "$1" in
    --execute|-e) execute=1; shift ;;
    --host) [ $# -ge 2 ] || { echo "--host needs a value"; exit 2; }; host=$2; shift 2 ;;
    *) printf 'unknown flag: %s\n' "$1"; exit 2 ;;
  esac
done

body=$(cat <<'EOF'
set -u
failed=0
c=/mnt/c/home/code/ikhbat.org
h=/home/sy/code
for p in \
  $c/rel055-14a6876660.bundle $c/rel055-616b062114.bundle $c/rel055-fiber-recheck-remote.sh $c/rel055-filc-read.sh \
  $c/rel055-gates-remote.sh $c/rel055-lsan-remote.sh $c/rel055-nm-read.sh $c/rel055-probe.sh $c/rel055-reexport.log \
  $c/rel055-reexport-remote.sh $c/rel055-rerun-remote.sh $c/styleenv-be2db22521.bundle $c/styleenv-remote.sh \
  $c/nm-env-remote.sh $c/wp1-free-clones.sh $c/kill-tree.sh $c/lint-ref.sh $c/llm-eval.byn $c/llm-eval-recheck.sh \
  $c/recheck $c/compiler-linux.tar $c/runc-regen-remote.sh \
  $h/034-prompt.txt $h/034-followup.txt $h/034-followup2.txt $h/034-followup3.txt $h/112-brief.txt $h/drop-brief.txt \
  $h/f3-brief.txt $h/spawn-brief.txt $h/to-034.bundle $h/to-034c.bundle $h/fuzz-112.sh $h/ifzbig.log \
  $h/lsan-dev-055.sh $h/lsan-dev-check.sh $h/lsan-log.sh $h/lsan-remote.sh $h/regen-035-remote.sh \
  /home/sy/rcstore.MjTq; do
  if [ ! -e "$p" ] && [ ! -L "$p" ]; then echo "skip:  $p gone"; continue; fi
  d=$(dirname "$p")
  if top=$(git -C "$d" rev-parse --show-toplevel 2>/dev/null); then
    lsout=$(git -C "$top" ls-files --error-unmatch -- "$p" 2>&1) && lsrc=0 || lsrc=$?
    if [ $lsrc = 0 ]; then
      echo "refuse: $p is tracked by git in $top. Left alone."; failed=1; continue
    elif ! printf '%s' "$lsout" | grep -q 'did not match any file'; then
      echo "refuse: $p: git could not say whether it is tracked ($lsout). Left alone."; failed=1; continue
    fi
  else
    why=$(git -C "$d" rev-parse --show-toplevel 2>&1 >/dev/null || true)
    if ! printf '%s' "$why" | grep -q 'not a git repository'; then
      echo "refuse: $p: git could not say whether it is tracked ($why). Left alone."; failed=1; continue
    fi
  fi
  if ls -l /proc/[0-9]*/cwd /proc/[0-9]*/fd 2>/dev/null | grep -qF -- "-> $p"; then
    echo "keep:  $p (in use by a process)"; continue
  fi
  if [ "$EXECUTE" = 1 ]; then rm -rf -- "$p" && echo "removed $p" || { echo "failed: $p"; failed=1; }
  else echo "would remove $p ($(du -sh "$p" 2>/dev/null | cut -f1))"; fi
done
exit $failed
EOF
)

rc=0
printf 'EXECUTE=%s\n%s\n' "$execute" "$body" | ssh -- "$host" "wsl -d Debian -- bash -s" || rc=$?

cat <<'EOF'
== clones (idle and unused checks in remote-test-clones.sh; dry run first, add --execute to delete)
bash scripts/cleanup/remote-test-clones.sh --host wp1 --match bayan-fallout --match gspawn --match bayan-drop \
  --match bayan-bisect --match dropl22 --match l22tipg --match rel054runc --match bayan-runc-19cb
bash scripts/cleanup/remote-test-clones.sh --host wp1 --root /mnt/c/home/code/ikhbat.org --match gspawn
# after v0.5.5 is tagged:
bash scripts/cleanup/remote-test-clones.sh --host wp1 --match bayan-v055
EOF
if [ $execute = 1 ] && [ $rc != 0 ]; then exit 1; fi
exit 0

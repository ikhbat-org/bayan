#!/usr/bin/env bash
# Host side of scripts/hosts/run.sh (Linux test host, the test user): one step on one commit in a warm clone, in this order,
# stopping at the first failure:
#   1. env-check (scripts/hosts/env-check.sh beside this file, in the kit run.sh sends): git, cc, the pinned zig, the cap, disk,
#      and MemAvailable of at least <mem> less 2 GB (the cap is a ceiling; the step seldom fills it)
#   2. sync: ~/code/<clone> (git init on first use) fetches <bundle>, checks out <sha> detached, and refuses unless HEAD is <sha>
#   3. suite and golden: stage 1 by bootstrap-build.sh --cache --out tmp/hosts-build under the cap (it checks zig again, from
#      the clone), as BAYAN_EXE
#   4. the step, under systemd-run --user --scope -p MemoryMax=<mem>
#   5. always, on exit: the run's zig caches (<clone>/tmp/zig-global, global and local, set by ZIG_GLOBAL_CACHE_DIR and
#      ZIG_LOCAL_CACHE_DIR so zig writes nowhere else) are removed, unless --keep-zig-cache (owner 2026-12-15: zig cache
#      cleared after each run). One run per clone at a time (flock on ~/code/<clone>.lock); runs in other clones keep their
#      own caches.
# usage: in-clone.sh --bundle B --sha S --clone NAME --mem M --jobs J --disk-gb N [--keep-zig-cache] [--update] <step> [args...]
# steps:
#   check                     steps 1 only (no clone)
#   setup                     scripts/hosts/install-zig.sh, ~/.cache/zig (left by runs before these scripts) removed, step 1
#   suite [test.sh args]      bash scripts/test.sh --jobs J <args>; prints test.sh's part rows and failed lines
#   golden <selector>...      bayan test tests/cases --only <selector>, each; --update sets BAYAN_UPDATE=1 (rewrite expected)
#   regen [base]              bootstrap/ regenerated as scripts/selfhost/land.sh does, stage 0 from <base> (default dev)
#   prepush                   scripts/ci/pre-push.sh <sha> after fetching origin dev and main (public repo)
# After golden and regen, the tracked files they changed and the new ones are packed to ~/code/.hosts/<clone>-changes.tar
# for run.sh to bring back. The last line is always `result <step> rc=<n> <seconds>s`.
set -u
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
bundle=""; sha=""; clone=""; mem=""; jobs=""; disk=30; keep=0; upd=0
while [ $# -gt 0 ]; do
  case "$1" in
    (--bundle) bundle=$2; shift 2 ;;
    (--sha) sha=$2; shift 2 ;;
    (--clone) clone=$2; shift 2 ;;
    (--mem) mem=$2; shift 2 ;;
    (--jobs) jobs=$2; shift 2 ;;
    (--disk-gb) disk=$2; shift 2 ;;
    (--keep-zig-cache) keep=1; shift ;;
    (--update) upd=1; shift ;;
    (--*) echo "in-clone: unexpected option '$1'" >&2; exit 2 ;;
    (*) break ;;
  esac
done
[ $# -ge 1 ] || { echo "in-clone: no step (check, setup, suite, golden, regen, prepush)" >&2; exit 2; }
step=$1; shift
case "$step" in (check|setup|suite|golden|regen|prepush) ;; (*) echo "in-clone: unknown step '$step'" >&2; exit 2 ;; esac
# the clone name becomes ~/code/<clone> and is removed under; one plain path component only
case "$clone" in (""|.*|*[!A-Za-z0-9._-]*) [ -z "$clone" ] || { echo "in-clone: bad clone name '$clone'" >&2; exit 2; } ;; esac
export PATH="$HOME/.local/bin:$PATH"
t0=$(date +%s)
finish() { echo "result $step rc=$1 $(( $(date +%s) - t0 ))s"; exit "$1"; }
memgb=${mem%G}; case "$memgb" in (""|*[!0-9]*) memgb="" ;; (*) memgb=$(( memgb > 3 ? memgb - 2 : 1 )) ;; esac

if [ "$step" = setup ]; then
  bash "$here/install-zig.sh" || finish 1
  rm -rf "$HOME/.cache/zig"
  bash "$here/env-check.sh" --git --cc --zig --cap --disk-gb "$disk"; finish $?
fi
bash "$here/env-check.sh" --git --cc --zig --cap --disk-gb "$disk" ${memgb:+--mem-gb "$memgb"} || finish 2
[ "$step" = check ] && finish 0
for v in bundle sha clone mem jobs; do eval "[ -n \"\$$v\" ]" || { echo "in-clone: --$v is required for $step" >&2; finish 2; }; done

d=$HOME/code/$clone
mkdir -p "$HOME/code/.hosts"
exec 9> "$d.lock"
flock -n 9 || { echo "in-clone: $d is busy ($d.lock)" >&2; finish 1; }
zcache=$d/tmp/zig-global
cleanup_zig() { [ $keep = 1 ] || rm -rf "$zcache"; }
trap cleanup_zig EXIT
[ -d "$d/.git" ] || git init -q "$d" || finish 1
cd "$d" || finish 1
git fetch -q -f "$bundle" '+refs/heads/*:refs/heads/*' '+refs/hosts/*:refs/hosts/*' || { echo "in-clone: fetch from $bundle failed" >&2; finish 1; }
git checkout -q -f --detach "$sha" || { echo "in-clone: checkout $sha failed" >&2; finish 1; }
[ "$(git rev-parse HEAD)" = "$(git rev-parse "$sha^{commit}")" ] || { echo "in-clone: HEAD is not $sha" >&2; finish 1; }
# the warm clone keeps untracked files across checkouts (expected files from an earlier --update); they would change what this
# run tests and what it packs. They move to tmp/hosts-stale/<time>/ (ignored, nothing is deleted); ignored files stay.
stale=tmp/hosts-stale/$(date +%Y%m%d-%H%M%S)
git ls-files --others --exclude-standard | while IFS= read -r f; do
  mkdir -p "$stale/$(dirname "$f")" && mv "$f" "$stale/$f" || exit 1
done || { echo "in-clone: moving untracked files to $stale failed" >&2; finish 1; }
[ ! -d "$stale" ] || echo "in-clone: untracked files from an earlier run moved to $stale"
changes=$HOME/code/.hosts/$clone-changes.tar
rm -f "$changes" "$changes.n"
mkdir -p tmp
export ZIG_GLOBAL_CACHE_DIR=$zcache ZIG_LOCAL_CACHE_DIR=$zcache/local
[ $upd = 1 ] && export BAYAN_UPDATE=1
cap=(systemd-run --user --scope -q -p "MemoryMax=$mem")
echo "in-clone: $clone $(git rev-parse --short=10 HEAD) step $step mem $mem jobs $jobs load $(cut -d' ' -f1-3 /proc/loadavg)"

# files left untracked by earlier runs are not this run's changes
git ls-files --others --exclude-standard | sort > tmp/hosts-untracked-before.txt
if [ "$step" = suite ] || [ "$step" = golden ]; then
  "${cap[@]}" bash scripts/bootstrap-build.sh --cache --out tmp/hosts-build > tmp/hosts-build.log 2>&1 \
    || { tail -5 tmp/hosts-build.log; echo "in-clone: stage 1 build failed (tmp/hosts-build.log)" >&2; finish 1; }
  export BAYAN_EXE=$d/tmp/hosts-build/bayan-stage1
fi
log=tmp/hosts-$step.log
# the tar holds the changed files, <tar>.n their count (0: no tar); run.sh reads the count first, so a lost transfer is an error,
# never "no changes"
pack() {
  local f=$changes n del
  # a tar cannot carry a deletion: refuse rather than hand back part of the change
  del=$(git diff --name-only --diff-filter=D)
  [ -z "$del" ] || { echo "in-clone: the step deleted tracked files, which the changes tar cannot carry: $del" >&2; return 1; }
  { git diff --name-only; git ls-files --others --exclude-standard | sort | comm -23 - tmp/hosts-untracked-before.txt; } | sort -u > tmp/hosts-changes.txt
  n=$(wc -l < tmp/hosts-changes.txt | tr -d ' ')
  if [ "$n" -gt 0 ]; then
    tar -cf "$f" -T tmp/hosts-changes.txt || { echo "in-clone: packing the changes failed" >&2; rm -f "$f"; return 1; }
  fi
  echo "$n" > "$f.n" || { echo "in-clone: writing $f.n failed" >&2; rm -f "$f"; return 1; }
  echo "changes: $n files"
}
rc=0
case "$step" in
  (suite)
    "${cap[@]}" bash scripts/test.sh --jobs "$jobs" "$@" > "$log" 2>&1 || rc=$?
    grep -aE '^test: |^(failed|timed out) |^FAIL|✗' "$log" | head -60 ;;
  (golden)
    [ $# -ge 1 ] || { echo "in-clone: golden needs at least one selector" >&2; finish 2; }
    : > "$log"
    for s in "$@"; do "${cap[@]}" "$BAYAN_EXE" test tests/cases --only "$s" >> "$log" 2>&1 || rc=1; done
    grep -aE '^(failed|timed out) |passed.*failed|[0-9]+ passed' "$log" | tail -20
    pack || rc=1 ;;
  (regen)
    # as scripts/selfhost/land.sh: stage 0 is <base>'s bootstrap (scripts/pinned-bayan.sh), it builds this commit's src/driver
    # (stage 1), and stage 1 emits bootstrap/bayan.c
    base=${1:-dev}
    s0=$(PINNED_BAYAN_REF="$base" "${cap[@]}" bash scripts/pinned-bayan.sh 2> "$log") || { tail -20 "$log"; echo "in-clone: pinned-bayan.sh for $base failed" >&2; finish 1; }
    case "$s0" in (/*) ;; (*) s0=$d/$s0 ;; esac
    mkdir -p tmp/bootstrap/stage1
    "${cap[@]}" bash -c "nice '$s0' build --package src -o tmp/bootstrap/stage1/bayan src/driver && nice tmp/bootstrap/stage1/bayan build --emit-c --mode safe --package src src/driver > tmp/bootstrap/stage1/bayan.c" >> "$log" 2>&1 || rc=$?
    if [ $rc = 0 ]; then
      cp tmp/bootstrap/stage1/bayan.c bootstrap/bayan.c && cp runtime/bayan-rt.h runtime/bayan-rt.c bootstrap/ || rc=1
      git status --porcelain -- bootstrap/ | head -5
      pack || rc=1
    else tail -20 "$log"; fi ;;
  (prepush)
    git fetch -q https://github.com/ikhbat-org/bayan '+refs/heads/dev:refs/remotes/origin/dev' '+refs/heads/main:refs/remotes/origin/main' \
      || { echo "in-clone: fetch of origin dev/main failed" >&2; finish 1; }
    "${cap[@]}" bash scripts/ci/pre-push.sh "$sha" > "$log" 2>&1 || rc=$?
    tail -8 "$log" ;;
esac
finish $rc

#!/usr/bin/env bash
# Host side of scripts/hosts/run.sh (Linux test host, the test user): one step on one commit in a warm clone, in this order,
# stopping at the first failure:
#   1. env-check (scripts/hosts/env-check.sh beside this file, in the kit run.sh sends): git, cc, the pinned zig, the cap, disk,
#      and MemAvailable of at least <mem> less 2 GB (the cap is a ceiling; the step seldom fills it)
#   2. sync: ~/code/<clone> (git init on first use) fetches <bundle>, checks out <sha> detached, and refuses unless HEAD is <sha>
#   3. suite and golden: stage 1 by bootstrap-build.sh --cache --out tmp/hosts-build under the cap (it checks zig again, from
#      the clone), as BAYAN_EXE
#   4. the step, under systemd-run --user --scope -p MemoryMax=<mem>
#   5. zig's global cache is shared by every clone of the host, ~/code/.hosts/zig-cache (ZIG_GLOBAL_CACHE_DIR; zig's cache is
#      safe for concurrent use), kept between runs and deleted before a run when it exceeds 4 GB; the local cache is
#      <clone>/tmp/zig-local, deleted before a run over 8 GB. Before the disk test (after the flock, so one run per clone): this clone's tmp/hosts-stale/*
#      and tmp/test.* older than 24 h are deleted, and when free disk under $HOME is below --disk-gb + 10 GB,
#      scripts/cleanup/remote-test-clones.sh --all-idle --idle-hours 24 deletes idle test clones (not this one, not warm).
#      Both are logged as "in-clone: pruned ..." / "in-clone: prune: ..." lines. --keep-zig-cache is accepted and does nothing.
# usage: in-clone.sh --bundle B --sha S --clone NAME --mem M --jobs J --disk-gb N [--keep-zig-cache] [--no-shared-cache] [--update] <step> [args...]
# steps:
#   check                     steps 1 only (no clone)
#   setup                     scripts/hosts/install-zig.sh, ~/.cache/zig (left by runs before these scripts) removed, step 1
#   prune                     delete finished test clones under ~/code (not this clone, not warm, not locked or busy)
#   suite [test.sh args]      bash scripts/test.sh --jobs J <args>; prints test.sh's part rows and failed lines
#   golden <selector>...      bayan test tests/cases --only <selector> for all selectors in one run with --jobs J; --update sets BAYAN_UPDATE=1 (rewrite expected)
#   regen [base]              bootstrap/ regenerated as scripts/selfhost/land.sh does, stage 0 from <base> (default dev)
#   script <path> [args]      bash <path> <args> under the cap, its output streamed line by line (and to tmp/hosts-script.log); no stage 1 built here
#   prepush                   scripts/ci/pre-push.sh <sha> after fetching origin dev and main (public repo)
#   leakshapes [run/<case>...] scripts/hardening/sanitize.sh --leak-shapes [--also ...] with stage 1 (the leak-shape gate, release 0.5.8):
#                             ASan + LSan over run/leak-shape-* and any extra run/<case> selectors, failing on any ASan report or leak
#                             over allowance (leak-shape-gaps.tsv for leak-shape-*, lsan-ratchet.tsv or 0 for extra cases); prints
#                             `leak-shapes: skipped ...` and passes off Linux; a compiler with no ASan fails it; progress lines stream every 60 s
# After golden and regen, the tracked files they changed and the new ones are packed to ~/code/.hosts/<clone>-changes.tar
# for run.sh to bring back. The last line is always `result <step> rc=<n> <seconds>s`.
set -u
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
bundle=""; sha=""; clone=""; mem=""; jobs=""; disk=30; keep=0; upd=0; noshare=0; have_origin=0; refresh_origin=0
while [ $# -gt 0 ]; do
  case "$1" in
    (--bundle) bundle=$2; shift 2 ;;
    (--sha) sha=$2; shift 2 ;;
    (--clone) clone=$2; shift 2 ;;
    (--mem) mem=$2; shift 2 ;;
    (--jobs) jobs=$2; shift 2 ;;
    (--disk-gb) disk=$2; shift 2 ;;
    (--no-shared-cache) noshare=1; shift ;;
    (--keep-zig-cache) keep=1; shift ;;
    (--update) upd=1; shift ;;
    (--have-origin-refs) have_origin=1; shift ;;
    (--refresh-origin) refresh_origin=1; shift ;;
    (--*) echo "in-clone: unexpected option '$1'" >&2; exit 2 ;;
    (*) break ;;
  esac
done
[ $# -ge 1 ] || { echo "in-clone: no step (check, setup, prune, suite, golden, regen, prepush, leakshapes)" >&2; exit 2; }
step=$1; shift
case "$step" in (check|setup|prune|suite|golden|regen|prepush|leakshapes|script) ;; (*) echo "in-clone: unknown step '$step'" >&2; exit 2 ;; esac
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
if [ "$step" = check ]; then
  bash "$here/env-check.sh" --git --cc --zig --cap --disk-gb "$disk" ${memgb:+--mem-gb "$memgb"} || finish 2
  finish 0
fi
if [ "$step" = prune ]; then
  if [ ! -f "$here/../cleanup/remote-test-clones.sh" ]; then
    echo "in-clone: prune: remote-test-clones.sh not found" >&2
    finish 1
  fi
  matches=(); keeps=(--keep warm)
  [ -n "$clone" ] && keeps+=(--keep "$clone")
  for p in "$HOME/code"/*/; do
    [ -d "$p" ] || continue
    name=${p%/}; name=${name##*/}
    [ "$name" = warm ] || [ "$name" = "$clone" ] && continue
    case "$name" in (*[!A-Za-z0-9._-]*|?) continue ;; esac
    if [ -e "$HOME/code/$name.lock" ] && command -v flock >/dev/null 2>&1; then
      if ! flock -n "$HOME/code/$name.lock" true 2>/dev/null; then
        echo "in-clone: prune: keep:  $name (lock held)"
        keeps+=(--keep "$name")
        continue
      fi
    fi
    matches+=(--match "$name")
  done
  if [ ${#matches[@]} -eq 0 ]; then
    echo "in-clone: prune: total: 0 clones, 0 MB"
    finish 0
  fi
  bash "$here/../cleanup/remote-test-clones.sh" --host local --root "$HOME/code" "${matches[@]}" "${keeps[@]}" --idle-hours 0 --execute 2>&1 | sed 's/^/in-clone: prune: /'
  finish "${PIPESTATUS[0]}"
fi
for v in bundle sha clone mem jobs; do eval "[ -n \"\$$v\" ]" || { echo "in-clone: --$v is required for $step" >&2; finish 2; }; done

d=$HOME/code/$clone
mkdir -p "$HOME/code/.hosts"
exec 9> "$d.lock"
flock -n 9 || { echo "in-clone: $d is busy ($d.lock)" >&2; finish 1; }
# lru_trim_dir <dir> <cap_mb> <target_mb> <lockfile> <label>: trims oldest entries to target_mb under advisory flock (Spec 039 R17).
lru_trim_dir() {
  local dir=$1 cap=$2 target=$3 lock=$4 label=$5
  [ -d "$dir" ] || return 0
  local mb
  mb=$(du -sm "$dir" 2>/dev/null | awk '{print $1}')
  [ "${mb:-0}" -gt "$cap" ] || return 0
  (
    if command -v flock >/dev/null 2>&1; then
      mkdir -p "$(dirname "$lock")"
      exec 8> "$lock"
      flock 8 || exit 0
    fi
    mb=$(du -sm "$dir" 2>/dev/null | awk '{print $1}')
    [ "${mb:-0}" -gt "$cap" ] || exit 0
    echo "in-clone: $label $mb MB over $cap MB, LRU-trimming to $target MB"
    local cands=() p sub
    for p in "$dir"/*; do
      [ -e "$p" ] || continue
      case "$(basename "$p")" in
        (o|h|p|z|tmp)
          if [ -d "$p" ]; then
            for sub in "$p"/*; do [ -e "$sub" ] && cands+=("$sub"); done
          else
            cands+=("$p")
          fi ;;
        (*) cands+=("$p") ;;
      esac
    done
    [ ${#cands[@]} -gt 0 ] || exit 0
    local line entry mt em cur=$mb
    while IFS= read -r line; do
      entry=${line#* }
      [ -n "$entry" ] && [ -e "$entry" ] || continue
      em=$(du -sm "$entry" 2>/dev/null | awk '{print $1}')
      rm -rf "$entry" 2>/dev/null || true
      cur=$(( cur - ${em:-0} ))
      if [ "$cur" -le "$target" ]; then
        cur=$(du -sm "$dir" 2>/dev/null | awk '{print $1}')
        [ "${cur:-0}" -le "$target" ] && break
      fi
    done < <(
      for entry in "${cands[@]}"; do
        mt=$(stat -c %Y "$entry" 2>/dev/null || stat -f %m "$entry" 2>/dev/null || echo 0)
        printf '%s %s\n' "$mt" "$entry"
      done | sort -n
    )
    local after
    after=$(du -sm "$dir" 2>/dev/null | awk '{print $1}')
    echo "in-clone: $label trimmed to ${after:-0} MB"
  )
}

# zig's global cache is shared by all clones of this host (zig's cache is safe for concurrent use) and LRU-trimmed at 4 GB to 75% (3072 MB)
zcache=$HOME/code/.hosts/zig-cache
zcap=${IN_CLONE_ZIG_CAP_MB:-4096}; ztarget=$(( zcap * 3 / 4 ))
lru_trim_dir "$zcache" "$zcap" "$ztarget" "$HOME/code/.hosts/zig-cache.lock" "zig cache"
mkdir -p "$zcache"
export ZIG_GLOBAL_CACHE_DIR=$zcache
# the clone's local cache holds only what can be made again; LRU-trimmed at 8 GB to 75% (6144 MB)
lcap=${IN_CLONE_ZIG_LOCAL_CAP_MB:-8192}; ltarget=$(( lcap * 3 / 4 ))
lru_trim_dir "$d/tmp/zig-local" "$lcap" "$ltarget" "$HOME/code/.hosts/zig-local-$clone.lock" "zig local cache"
# the golden programs, the compiler's C cache, and pinned-bayan binaries are shared by the clones of this host too: entries are
# content-addressed and renamed into place whole; --no-shared-cache opts out.
if [ "$noshare" = 1 ]; then unset BAYAN_SHARED_CACHE BAYAN_PINNED_CACHE; export BAYAN_NO_SHARED_CACHE=1
else
  export BAYAN_SHARED_CACHE=$HOME/code/.hosts/bayan-cache; mkdir -p "$BAYAN_SHARED_CACHE"
  export BAYAN_PINNED_CACHE=$HOME/code/.hosts/pinned-bayan; mkdir -p "$BAYAN_PINNED_CACHE"
fi
# the age sweep is not a size bound (40 GB in a few days filled wp1): over 12 GB, the golden programs older than 3 h are removed
gmb=$(du -sm "$HOME/code/.hosts/bayan-cache/golden-programs" 2>/dev/null | cut -f1)
if [ "${gmb:-0}" -gt 12288 ]; then
  echo "in-clone: golden program cache $gmb MB over 12288 MB, removing what is older than 3 h"
  find "$HOME/code/.hosts/bayan-cache/golden-programs" -mindepth 1 -maxdepth 1 -mmin +180 -exec rm -rf {} + 2>/dev/null
fi
# disk auto-prune before the disk test: stale files of this clone, then idle test clones when the disk runs low
for p in "$d"/tmp/hosts-stale/* "$d"/tmp/test.*; do
  [ -e "$p" ] || continue
  [ -n "$(find "$p" -maxdepth 0 -mmin +1440 2>/dev/null)" ] && { echo "in-clone: pruned $p"; rm -rf "$p"; }
done
free_gb=$(df -Pk "$HOME" | awk 'NR==2 { print int($4 / 1048576) }')
if [ "${free_gb:-0}" -lt $(( disk + 10 )) ] && [ -f "$here/../cleanup/remote-test-clones.sh" ]; then
  echo "in-clone: ${free_gb} GB free under \$HOME, below $(( disk + 10 )) GB: pruning test clones idle 24 h"
  bash "$here/../cleanup/remote-test-clones.sh" --host local --root "$HOME/code" --all-idle --idle-hours 24 --keep "$clone" --execute 2>&1 | sed 's/^/in-clone: prune: /' || true
fi
bash "$here/env-check.sh" --git --cc --zig --cap --disk-gb "$disk" ${memgb:+--mem-gb "$memgb"} || finish 2
[ -d "$d/.git" ] || git init -q "$d" || finish 1
cd "$d" || finish 1
mkdir -p tmp
if [ "$bundle" != none ]; then
  git fetch -q -f "$bundle" '+refs/heads/*:refs/heads/*' '+refs/hosts/*:refs/hosts/*' '+refs/remotes/origin/*:refs/remotes/origin/*' || { echo "in-clone: fetch from $bundle failed" >&2; finish 1; }
fi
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
export ZIG_GLOBAL_CACHE_DIR=$zcache ZIG_LOCAL_CACHE_DIR=$d/tmp/zig-local
[ $upd = 1 ] && export BAYAN_UPDATE=1
cap=(systemd-run --user --scope -q -p "MemoryMax=$mem")
echo "in-clone: $clone $(git rev-parse --short=10 HEAD) step $step mem $mem jobs $jobs load $(cut -d' ' -f1-3 /proc/loadavg)"

# files left untracked by earlier runs are not this run's changes
git ls-files --others --exclude-standard | sort > tmp/hosts-untracked-before.txt
if [ "$step" = suite ] || [ "$step" = golden ] || [ "$step" = leakshapes ]; then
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
  (script)
    [ $# -ge 1 ] || { echo "in-clone: script needs a path" >&2; finish 2; }
    "${cap[@]}" bash "$@" 2>&1 | tee "$log"; rc=${PIPESTATUS[0]} ;;
  (suite)
    "${cap[@]}" bash scripts/test.sh --jobs "$jobs" "$@" > "$log" 2>&1 || rc=$?
    grep -aE '^test: |^(failed|timed out) |^FAIL|✗' "$log" | head -60 ;;
  (golden)
    [ $# -ge 1 ] || { echo "in-clone: golden needs at least one selector" >&2; finish 2; }
    : > "$log"
    sel=(); for s in "$@"; do sel+=(--only "$s"); done
    # plan 058 task 6 (Q1412): the ownership verifier on for every program a case builds, as scripts/test.sh
    BAYAN_VERIFY_OWNERSHIP=1 BAYAN_TEST_PROGRESS=1 "${cap[@]}" "$BAYAN_EXE" test tests/cases --jobs "$jobs" "${sel[@]}" >> "$log" 2>&1 || rc=1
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
  (leakshapes)
    also=()
    if [ $# -gt 0 ]; then
      printf '%s\n' "$@" > tmp/hosts-leakshapes-also.txt
      also=(--also tmp/hosts-leakshapes-also.txt)
    fi
    "${cap[@]}" bash scripts/hardening/sanitize.sh --leak-shapes ${also[@]+"${also[@]}"} 2>&1 | tee "$log"
    rc=${PIPESTATUS[0]} ;;
  (prepush)
    if [ "$have_origin" = 1 ] && [ "$refresh_origin" = 0 ] \
       && git rev-parse -q --verify refs/remotes/origin/dev^{commit} >/dev/null 2>&1 \
       && git rev-parse -q --verify refs/remotes/origin/main^{commit} >/dev/null 2>&1; then
      echo "in-clone: prepush using bundled origin/dev and origin/main refs"
    else
      git fetch -q https://github.com/ikhbat-org/bayan '+refs/heads/dev:refs/remotes/origin/dev' '+refs/heads/main:refs/remotes/origin/main' \
        || { echo "in-clone: fetch of origin dev/main failed" >&2; finish 1; }
    fi
    "${cap[@]}" bash scripts/ci/pre-push.sh "$sha" > "$log" 2>&1 || rc=$?
    tail -8 "$log" ;;
esac
finish $rc

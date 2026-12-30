#!/usr/bin/env bash
# Runs one step of the build process on a test host, from the working machine (owner 2026-12-15: one tracked, parameterized
# script instead of a fresh one per run). The host does the work in scripts/hosts/in-clone.sh: env-check first (pinned zig,
# cc, git, memory cap, disk, memory; exit 2 before anything builds), warm clone synced to the commit with a sha guard, the
# step under a MemoryMax scope, and the zig cache cleared at the end.
#   bash scripts/hosts/run.sh --host H [--ref REF] [--bundle FILE] [--clone NAME] [--mem M] [--jobs J] [--disk-gb N]
#                             [--keep-zig-cache] [--no-shared-cache] [--update] [--worktree WT [--commit MESSAGE]] [--log FILE] <step> [args...]
# --update (golden only): BAYAN_UPDATE=1 on the host, so the selectors' expected files are rewritten.
# H: a hosts.conf name (wp1, wlt1, bayan-test01); --mem, --jobs, --disk-gb default to its hosts.conf values.
# REF (default HEAD): the commit; it is bundled with the local dev (scripts/pinned-bayan.sh builds stage 0 from dev) unless
#   --bundle names a bundle already made (fan-suite.sh makes one for all hosts) holding a refs/hosts/run-<pid> ref at REF's commit.
# NAME (default warm): the clone, ~/code/<NAME> on the host; one run per clone at a time.
# Steps (in-clone.sh): check, setup, prune, suite [test.sh args], golden <selector>..., regen [base], prepush, leakshapes, script <path> [args].
# --worktree WT: after golden or regen, the files the step changed are copied into WT, whose HEAD must be the run's commit and
#   whose tree must be clean; --commit MESSAGE then commits them there (regen with no change: an empty commit with the
#   `Bootstrap-unchanged: <sha>` trailer scripts/ci/bootstrap-fresh.sh reads, as land.sh writes).
# Output: the host's lines, its last line `result <step> rc=<n> <s>s`; the full log in --log (default
# tmp/hosts/<host>-<step>-<sha10>.log). Exit: the step's rc; 2 usage, env-check or transport.
# Arguments to the step and paths must hold no whitespace or quotes (they ride in one remote command line).
set -uo pipefail
root="$(git rev-parse --show-toplevel)" || exit 2
. "$root/scripts/hosts/lib.sh"
host=""; ref=HEAD; bundle=""; clone=warm; mem=""; jobs=""; disk=""; keep=""; noshare=""; upd=""; wt=""; msg=""; log=""
while [ $# -gt 0 ]; do
  case "$1" in
    (--host|--ref|--bundle|--clone|--mem|--jobs|--disk-gb|--worktree|--commit|--log)
      [ $# -ge 2 ] || { echo "run.sh: $1 expects a value" >&2; exit 2; }
      case "$1" in (--host) host=$2 ;; (--ref) ref=$2 ;; (--bundle) bundle=$2 ;; (--clone) clone=$2 ;; (--mem) mem=$2 ;;
        (--jobs) jobs=$2 ;; (--disk-gb) disk=$2 ;; (--worktree) wt=$2 ;; (--commit) msg=$2 ;; (--log) log=$2 ;; esac
      shift 2 ;;
    (--keep-zig-cache) keep=--keep-zig-cache; shift ;;
    (--no-shared-cache) noshare=--no-shared-cache; shift ;;
    (--update) upd=--update; shift ;;
    (--*) echo "run.sh: unexpected option '$1'" >&2; exit 2 ;;
    (*) break ;;
  esac
done
[ $# -ge 1 ] || { echo "run.sh: no step (check, setup, prune, suite, golden, regen, prepush, leakshapes)" >&2; exit 2; }
step=$1; shift
case "$step" in (check|setup|prune|suite|golden|regen|prepush|leakshapes|script) ;; (*) echo "run.sh: unknown step '$step'" >&2; exit 2 ;; esac
[ -z "$upd" ] || [ "$step" = golden ] || { echo "run.sh: --update is for golden" >&2; exit 2; }
# every value reaches `bash -lc` on the host: letters, digits and . _ / : = @ + , - only
for a in "$host" "$clone" "$bundle" "$mem" "$jobs" "$disk" "$@"; do
  case "$a" in (*[!A-Za-z0-9._/:=@+,-]*) echo "run.sh: '$a' holds a character other than letters, digits and . _ / : = @ + , -" >&2; exit 2 ;; esac
done
# the clone name becomes ~/code/<clone> and ~/code/.hosts/kit-<clone>, both removed and rewritten: one plain path component
case "$clone" in (.*|*[!A-Za-z0-9._-]*) echo "run.sh: bad clone name '$clone'" >&2; exit 2 ;; esac
conf=$(host_conf "$host") || { echo "run.sh: '$host' is not in scripts/hosts/hosts.conf" >&2; exit 2; }
read -r _ cmem cjobs cdisk _ <<EOF
$conf
EOF
mem=${mem:-$cmem}; jobs=${jobs:-$cjobs}; disk=${disk:-$cdisk}
[ -z "$msg" ] || [ -n "$wt" ] || { echo "run.sh: --commit needs --worktree" >&2; exit 2; }
sha=$(git rev-parse --verify -q "$ref^{commit}") || { echo "run.sh: unknown ref '$ref'" >&2; exit 2; }
s10=${sha:0:10}
mkdir -p "$root/tmp/hosts"
log=${log:-$root/tmp/hosts/$host-$step-$s10.log}
if [ -n "$wt" ]; then
  [ "$(git -C "$wt" rev-parse HEAD 2>/dev/null)" = "$sha" ] || { echo "run.sh: $wt is not at $s10" >&2; exit 2; }
  [ -z "$(git -C "$wt" status --porcelain)" ] || { echo "run.sh: $wt has uncommitted changes" >&2; exit 2; }
fi

host_up "$host" || exit 2
# the kit: this checkout's scripts/hosts, scripts/cleanup/remote-test-clones.sh (disk auto-prune), scripts/ci/install-zig.sh and .zig-version, the same on every host
# one kit file per run here (fan-suite.sh runs several at once) and one kit dir per clone on the host
kit="$root/tmp/hosts/kit-$host-$$.tar"
runref=""; mybundle=""
trap 'rm -f "$kit" $mybundle; [ -z "$runref" ] || git update-ref -d "$runref" 2>/dev/null' EXIT
rk="~/code/.hosts/kit-$clone"
# COPYFILE_DISABLE, --no-xattrs: macOS tar adds its metadata, which GNU tar on the host warns about
COPYFILE_DISABLE=1 tar --no-xattrs -cf "$kit" -C "$root" scripts/hosts scripts/cleanup/remote-test-clones.sh scripts/ci/install-zig.sh .zig-version || exit 2
host_put "$host" "$kit" "$rk.tar" || { echo "run.sh: sending the kit to $host failed" >&2; exit 2; }
# Unpack the kit and probe the remote clone's existing refs in one SSH round trip (Spec 039 R16).
probe=$(host_sh "$host" "rm -rf $rk && mkdir -p $rk && tar -xf $rk.tar -C $rk && rm -f $rk.tar && { git -C ~/code/$clone rev-parse -q --verify HEAD 2>/dev/null | sed s/^/REMOTE_HEAD=/; git -C ~/code/$clone rev-parse -q --verify refs/heads/dev 2>/dev/null | sed s/^/REMOTE_DEV=/; git -C ~/code/$clone rev-parse -q --verify refs/remotes/origin/dev 2>/dev/null | sed s/^/REMOTE_ODEV=/; git -C ~/code/$clone rev-parse -q --verify refs/remotes/origin/main 2>/dev/null | sed s/^/REMOTE_OMAIN=/; true; }") || exit 2
rhead=$(printf '%s\n' "$probe" | sed -n 's/^REMOTE_HEAD=//p' | head -n 1)
rdev=$(printf '%s\n' "$probe" | sed -n 's/^REMOTE_DEV=//p' | head -n 1)
rodev=$(printf '%s\n' "$probe" | sed -n 's/^REMOTE_ODEV=//p' | head -n 1)
romain=$(printf '%s\n' "$probe" | sed -n 's/^REMOTE_OMAIN=//p' | head -n 1)

args=(--clone "$clone" --mem "$mem" --jobs "$jobs" --disk-gb "$disk" $keep $noshare $upd)
rb=""
case "$step" in (check|setup|prune) ;; (*)
  have_origin=0
  if [ -z "$bundle" ]; then
    # a ref and a bundle file per run: worktrees of one repo share refs, and runs start at once
    runref="refs/hosts/run-$$"
    git update-ref "$runref" "$sha" || exit 2
    targets=("$runref")
    ldev=$(git rev-parse -q --verify dev^{commit} 2>/dev/null || true)
    [ -n "$ldev" ] && targets+=(dev)
    lodev=""; lomain=""
    if [ "$step" = prepush ]; then
      lodev=$(git rev-parse -q --verify refs/remotes/origin/dev^{commit} 2>/dev/null || true)
      lomain=$(git rev-parse -q --verify refs/remotes/origin/main^{commit} 2>/dev/null || true)
      if [ -n "$lodev" ] && [ -n "$lomain" ]; then
        targets+=(refs/remotes/origin/dev refs/remotes/origin/main)
        have_origin=1
      fi
    fi
    # Build incremental exclusions from remote refs that exist locally (Spec 039 R16).
    excludes=()
    for b in "$rhead" "$rdev" "$rodev" "$romain"; do
      case "$b" in
        ([0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f])
          git cat-file -e "$b^{commit}" 2>/dev/null && excludes+=("^$b") ;;
      esac
    done
    bundle="$root/tmp/hosts/$s10-$$.bundle"; mybundle=$bundle
    skip_bundle=0
    if [ ${#excludes[@]} -gt 0 ]; then
      new_objs=$(git rev-list --count "${targets[@]}" "${excludes[@]}" 2>/dev/null || echo -1)
      if [ "$new_objs" = 0 ] && [ "$rhead" = "$sha" ] && [ "$rdev" = "$ldev" ] \
         && { [ $have_origin = 0 ] || { [ "$rodev" = "$lodev" ] && [ "$romain" = "$lomain" ]; }; }; then
        skip_bundle=1
      elif [ "$new_objs" != 0 ] && git bundle create -q "$bundle" "${targets[@]}" "${excludes[@]}" 2>/dev/null; then
        :
      else
        git bundle create -q "$bundle" "${targets[@]}" 2>/dev/null || { echo "run.sh: git bundle failed" >&2; exit 2; }
      fi
    else
      git bundle create -q "$bundle" "${targets[@]}" 2>/dev/null || { echo "run.sh: git bundle failed" >&2; exit 2; }
    fi
    git update-ref -d "$runref"; runref=""
    if [ $skip_bundle = 1 ]; then
      args+=(--bundle none --sha "$sha")
    else
      rb="~/code/.hosts/$(basename "$bundle")"
      host_put "$host" "$bundle" "$rb" || { echo "run.sh: sending the bundle to $host failed" >&2; exit 2; }
      args+=(--bundle "$rb" --sha "$sha")
    fi
    [ $have_origin = 1 ] && args+=(--have-origin-refs)
  else
    rb="~/code/.hosts/$(basename "$bundle")"
    host_put "$host" "$bundle" "$rb" || { echo "run.sh: sending the bundle to $host failed" >&2; exit 2; }
    args+=(--bundle "$rb" --sha "$sha")
  fi ;;
esac
echo "run.sh: $host $step $s10 clone $clone mem $mem jobs $jobs log $log"
host_sh "$host" "bash $rk/scripts/hosts/in-clone.sh ${args[*]} $step $*" > "$log" 2>&1
rc=$?
grep -av '^\*\*' "$log" | tail -70
res=$(grep -a '^result ' "$log" | tail -1)
[ -n "$res" ] || { echo "run.sh: no result line from $host (transport rc=$rc)" >&2; exit 2; }
rc=${res#*rc=}; rc=${rc%% *}
[ -z "$rb" ] || host_sh "$host" "rm -f $rb" || true

if [ -n "$wt" ] && [ "$rc" = 0 ] && { [ "$step" = golden ] || [ "$step" = regen ]; }; then
  fetch_changes "$host" "~/code/.hosts/$clone-changes.tar" "$root/tmp/hosts/$host-$clone-changes.tar" "$wt" "$sha" || exit 1
  if [ -n "$msg" ]; then
    if [ -n "$(git -C "$wt" status --porcelain)" ]; then
      git -C "$wt" add -A && git -C "$wt" commit -q -m "$msg" || exit 1
    elif [ "$step" = regen ]; then
      git -C "$wt" commit -q --allow-empty -m "$msg, C unchanged

Bootstrap-unchanged: $sha" || exit 1
    fi
    git -C "$wt" log --oneline -1
  fi
fi
exit "$rc"

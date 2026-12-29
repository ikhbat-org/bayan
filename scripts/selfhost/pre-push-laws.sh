#!/bin/bash
# pre-push-laws.sh — the full tier of every enacted law (docs/laws/*.md with `status: enacted`): runs each law's own `check:` line
# with BAYAN_LAW_TIER=full, where the quick tier (unset, what `laws-check.js --run` and the merge gate run) runs a fixed seeded subset (spec 011 D11).
# An enacted law with no `check:` line fails the gate. Run it from the repo root before pushing; the laws-nightly workflow runs it too. It never pushes.
# BAYAN_LAWS_LEFT="L043 ..." names laws another job runs (ddc.yml runs L043 on the frozen compiler, the one job with .NET):
# each is printed as left and not run, and an id there that is not an enacted law fails the gate.
#   bash scripts/selfhost/pre-push-laws.sh [--shard i/N] [--list-enacted|--list] [laws-dir]
#   (default docs/laws; BAYAN_LAWS_DIR also sets it)
# --shard i/N deterministically partitions active enacted laws (outside BAYAN_LAWS_LEFT) across N shards by frontmatter
# timeout (longest-processing-time bin packing, default weight 60s, canonical order tie-break) so union(1..N) == all active
# enacted laws with zero drops and zero duplicates. --list-enacted prints the selected law ids (one per line) without running.
set -u
# R13 (spec 020): the laws gate and every law proof run never reuse a test result and record nothing. An inherited
# `on` is overridden, so a caller that switched reuse on cannot turn it on here.
export BAYAN_RESULT_CACHE=off

usage() {
  echo "usage: pre-push-laws.sh [--shard i/N] [--list-enacted|--list] [laws-dir]" >&2
  exit 2
}

shard_idx=""
shard_total=""
list_only=0
dir_arg=""

while [ $# -gt 0 ]; do
  case "$1" in
    --shard)
      [ $# -ge 2 ] || usage
      spec="$2"; shift 2
      ;;
    --shard=*)
      spec="${1#--shard=}"; shift
      ;;
    --list-enacted|--list)
      list_only=1; shift
      continue
      ;;
    -h|--help)
      usage
      ;;
    -*)
      echo "pre-push-laws.sh: unknown option '$1'" >&2
      usage
      ;;
    *)
      [ -z "$dir_arg" ] || { echo "pre-push-laws.sh: unexpected argument '$1'" >&2; usage; }
      dir_arg="$1"; shift
      continue
      ;;
  esac
  case "$spec" in
    */*)
      shard_idx="${spec%%/*}"
      shard_total="${spec#*/}"
      ;;
    *)
      echo "pre-push-laws.sh: invalid --shard '$spec' (expected i/N)" >&2
      exit 2
      ;;
  esac
  case "$shard_idx" in (''|*[!0-9]*) echo "pre-push-laws.sh: invalid --shard '$spec' (expected i/N)" >&2; exit 2 ;; esac
  case "$shard_total" in (''|*[!0-9]*) echo "pre-push-laws.sh: invalid --shard '$spec' (expected i/N)" >&2; exit 2 ;; esac
  if [ "$shard_total" -lt 1 ] || [ "$shard_idx" -lt 1 ] || [ "$shard_idx" -gt "$shard_total" ]; then
    echo "pre-push-laws.sh: --shard '$spec' out of range (need 1 <= i <= N, N >= 1)" >&2
    exit 2
  fi
done

cd "$(dirname "$0")/../.."
dir=${dir_arg:-${BAYAN_LAWS_DIR:-docs/laws}}
export BAYAN_LAW_TIER=full

front() {
  awk -v k="$1" '/^---[ \t]*$/ { if (++n == 2) exit; next } n == 1 && index($0, k ":") == 1 { sub(/^[^:]*: */, ""); sub(/[ \t\r]+$/, ""); print; exit }' "$2"
}

failed=()
left=" ${BAYAN_LAWS_LEFT:-} "; seen=" "
active=""
idx=0

for f in "$dir"/0*.md; do
  [ -e "$f" ] || continue
  [ "$(front status "$f")" = enacted ] || continue
  id=$(front id "$f")
  case "$left" in
    *" $id "*)
      if [ "$list_only" = 0 ]; then
        echo "== $id left to another job (BAYAN_LAWS_LEFT)"
      fi
      seen="$seen$id "
      continue
      ;;
  esac
  weight=$(front timeout "$f")
  case "$weight" in (''|*[!0-9]*|0) weight=60 ;; esac
  idx=$((idx + 1))
  active="${active}${weight}	${idx}	${id}	${f}
"
done

for id in $left; do
  case "$seen" in
    *" $id "*) ;;
    *)
      msg="$id: in BAYAN_LAWS_LEFT but not an enacted law"
      if [ "$list_only" = 1 ]; then echo "$msg" >&2; else echo "$msg"; fi
      failed+=("$id")
      ;;
  esac
done

if [ "$list_only" = 1 ] && [ ${#failed[@]} -gt 0 ]; then
  exit 1
fi

if [ -n "$shard_total" ]; then
  selected="$(printf '%s' "$active" | awk -v shards="$shard_total" -v target="$shard_idx" '
    BEGIN { FS = "\t"; OFS = "\t" }
    NF >= 4 {
      m++
      w[m] = $1 + 0; ix[m] = $2 + 0; id[m] = $3; file[m] = $4
      ord[m] = m
    }
    END {
      for (a = 2; a <= m; a++) {
        key = ord[a]; b = a - 1
        while (b >= 1 && (w[ord[b]] < w[key] || (w[ord[b]] == w[key] && ix[ord[b]] > ix[key]))) {
          ord[b + 1] = ord[b]; b--
        }
        ord[b + 1] = key
      }
      for (s = 1; s <= shards; s++) load[s] = 0
      for (p = 1; p <= m; p++) {
        k = ord[p]; best = 1
        for (s = 2; s <= shards; s++) if (load[s] < load[best]) best = s
        shard_of[k] = best; load[best] += w[k]
      }
      for (k = 1; k <= m; k++) if (shard_of[k] == target) print id[k], file[k]
    }
  ')"
else
  selected="$(printf '%s' "$active" | awk 'BEGIN { FS = "\t"; OFS = "\t" } NF >= 4 { print $3, $4 }')"
fi

if [ "$list_only" = 1 ]; then
  if [ -n "$selected" ]; then
    printf '%s\n' "$selected" | awk -F'\t' '{ print $1 }'
  fi
  exit 0
fi

while IFS=$'\t' read -r id f; do
  [ -n "$id" ] || continue
  echo "== $id (full tier)"
  check=$(front check "$f")
  if [ -z "$check" ]; then echo "$id: no check: line in $f"; failed+=("$id"); continue; fi
  bash -c "$check" || failed+=("$id")
done <<EOF
$selected
EOF

if [ ${#failed[@]} = 0 ]; then
  if [ -n "$shard_total" ]; then
    echo "All enacted laws hold (full tier, shard $shard_idx/$shard_total)."
  else
    echo "All enacted laws hold (full tier)."
  fi
  exit 0
fi
echo "LAWS FAILED (full tier): ${failed[*]}"; exit 1

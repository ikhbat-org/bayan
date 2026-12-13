#!/usr/bin/env bash
# Sourced by sanitize.sh and sanitize.test.sh (plan 035): the LeakSanitizer report parsing and the leaked-bytes ratchet. It
# sets no shell options and runs nothing when sourced.

# lsan_key <report file>: the ratchet key of a report log/san.<program>.<pid>: run_<case> is <case>, any other program
# (runtime/tests/run.sh builds <name>.exe) is runtime/<name>.
lsan_key() {
    local prog=${1##*/san.}
    prog=${prog%.*}
    case $prog in
        run_*) echo "${prog#run_}" ;;
        *) echo "runtime/${prog%.exe}" ;;
    esac
}

# lsan_leaks <log dir>: `<key>\t<bytes>` per program with a leak report, the bytes summed over its report files, sorted by key.
lsan_leaks() {
    local f
    for f in "$1"/san.*; do
        [ -f "$f" ] && grep -q 'ERROR: LeakSanitizer' "$f" || continue
        printf '%s\t%s\n' "$(lsan_key "$f")" \
            "$(sed -nE 's/^SUMMARY: AddressSanitizer: ([0-9]+) byte\(s\) leaked in .*/\1/p' "$f" | awk '{ n += $1 } END { printf "%.0f", n }')"
    done | awk -F'\t' '{ s[$1] += $2 } END { for (k in s) printf "%s\t%.0f\n", k, s[k] }' | LC_ALL=C sort
}

# lsan_findings <log dir>: `  finding <key>: <first line>` for each report holding an ASan error that is not a leak.
lsan_findings() {
    local f
    for f in "$1"/san.*; do
        [ -f "$f" ] && grep -q 'ERROR: AddressSanitizer' "$f" || continue
        echo "  finding $(lsan_key "$f"): $(grep -m1 'ERROR: AddressSanitizer' "$f" | cut -c1-160)"
    done
}

# lsan_compare <ratchet file> <leaks file>: `  leak <key>: <N> bytes (ratchet <R>)` for a key over its row (no row is 0),
# `  lower ...` for one under it, sorted.
lsan_compare() {
    awk -F'\t' '
        FILENAME == ARGV[1] { if ($0 !~ /^#/ && NF >= 2) old[$1] = $2; next }
        { r = ($1 in old) ? old[$1] : 0; seen[$1] = 1
          if ($2 + 0 > r + 0) printf "  leak %s: %.0f bytes (ratchet %.0f)\n", $1, $2, r
          else if ($2 + 0 < r + 0) printf "  lower %s: %.0f bytes (ratchet %.0f)\n", $1, $2, r }
        END { for (k in old) if (!(k in seen) && old[k] + 0 > 0) printf "  lower %s: 0 bytes (ratchet %.0f)\n", k, old[k] }
    ' "$1" "$2" | LC_ALL=C sort
}

# lsan_update <ratchet file> <leaks file> [seed]: rewrites the ratchet with the comment lines, then each leaking key at its
# measured value; a key over its row keeps the row (a key with no row is over 0 and gets none), a key that no longer leaks is
# dropped. With seed=1 (--lsan-seed) every measured key is written as measured, raised rows included: the deliberate baseline.
lsan_update() {
    local src=$1 seed=${3:-0}
    [ -f "$src" ] || src=/dev/null
    {
        grep '^#' "$src"
        awk -F'\t' -v seed="$seed" '
            FILENAME == ARGV[1] { if ($0 !~ /^#/ && NF >= 2) old[$1] = $2; next }
            seed == 1 && $2 + 0 > 0 { printf "%s\t%.0f\n", $1, $2; next }
            ($1 in old) && $2 + 0 > 0 { printf "%s\t%.0f\n", $1, ($2 + 0 <= old[$1] + 0) ? $2 : old[$1] }
        ' "$src" "$2" | LC_ALL=C sort
    } > "$1.new" && mv "$1.new" "$1"
}

# lsan_report <log dir> <ratchet file> [update]: the first line is `leaking <k> keys, <b> bytes; over ratchet <n>`, then the
# leak and lower lines, then the ASan findings. Returns 3 when a key is over its ratchet or there is a finding, else 0.
# update=1 (--lsan-update) lowers rows after the comparison; update=2 (--lsan-seed) rewrites the ratchet first, so only
# ASan findings fail a seeding run.
lsan_report() {
    local dir=$1 ratchet=$2 update=${3:-0} src=$2 over found counts
    lsan_leaks "$dir" > "$dir/leaks.tsv"
    [ "$update" != 2 ] || lsan_update "$ratchet" "$dir/leaks.tsv" 1
    [ -f "$src" ] || src=/dev/null
    counts=$(awk -F'\t' 'NF { k++; b += $2 } END { printf "%d keys, %.0f bytes", k, b }' "$dir/leaks.tsv")
    over=$(lsan_compare "$src" "$dir/leaks.tsv")
    found=$(lsan_findings "$dir")
    echo "leaking $counts; over ratchet $(printf '%s\n' "$over" | grep -c '^  leak ')"
    [ -z "$over" ] || printf '%s\n' "$over"
    [ -z "$found" ] || printf '%s\n' "$found"
    [ "$update" != 1 ] || lsan_update "$ratchet" "$dir/leaks.tsv"
    [ -z "$found" ] && ! printf '%s\n' "$over" | grep -q '^  leak ' || return 3
}

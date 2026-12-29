#!/usr/bin/env bash
# Sourced by sanitize.sh and sanitize.test.sh (plan 035): the LeakSanitizer report parsing and the leaked-bytes ratchet. It
# sets no shell options and runs nothing when sourced.

# lsan_key <report file>: the ratchet key of a report log/san.<program>.<pid>: run_<case> is <case>,
# driver/tooling binaries (bayan, bayan-lsp, bayan-mcp) are tools/<name>, any other program
# (runtime/tests/run.sh builds <name>.exe) is runtime/<name>.
lsan_key() {
    local prog=${1##*/san.}
    prog=${prog%.*}
    case $prog in
        run_*) echo "${prog#run_}" ;;
        bayan|bayan-lsp|bayan-mcp) echo "tools/$prog" ;;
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

# lsan_truncated <log dir>: `  harness <key>: leak report without a SUMMARY line` for each report holding `ERROR: LeakSanitizer` but no
# parseable `SUMMARY: AddressSanitizer: N byte(s) leaked`: a truncated report, so its bytes are unknown, not 0.
lsan_truncated() {
    local f
    for f in "$1"/san.*; do
        [ -f "$f" ] && grep -q 'ERROR: LeakSanitizer' "$f" || continue
        grep -qE '^SUMMARY: AddressSanitizer: [0-9]+ byte\(s\) leaked in ' "$f" ||
            echo "  harness $(lsan_key "$f"): leak report without a SUMMARY line (truncated)"
    done
}

# lsan_findings <log dir>: `  finding <key>: <first line>` for each report holding an ASan error that is not a leak.
lsan_findings() {
    local f
    for f in "$1"/san.*; do
        [ -f "$f" ] && grep -q 'ERROR: AddressSanitizer' "$f" || continue
        echo "  finding $(lsan_key "$f"): $(grep -m1 'ERROR: AddressSanitizer' "$f" | cut -c1-160)"
    done
}

# lsan_fatal <log dir>: `  harness <key>: LeakSanitizer fatal error` for each report holding that fatal error: leak detection
# did not run for that program, so it is not a finding but a harness failure.
lsan_fatal() {
    local f
    for f in "$1"/san.*; do
        [ -f "$f" ] && grep -q 'LeakSanitizer has encountered a fatal error' "$f" || continue
        echo "  harness $(lsan_key "$f"): LeakSanitizer has encountered a fatal error"
    done
}

# lsan_check_ratchet <ratchet file>: a missing file is fine; a row (not a comment or blank line) that is not exactly
# `<key>\t<bytes>` with bytes a non-negative integer prints `  harness <file> line <n>: ...` and returns 1, as does a repeated key (`duplicate key <key>`).
lsan_check_ratchet() {
    [ -f "$1" ] || return 0
    awk -F'\t' -v f="$1" '
        /^#/ || /^$/ { next }
        !(NF == 2 && $1 != "" && $2 ~ /^[0-9]+$/) { printf "  harness %s line %d: not `<key><TAB><bytes>`: %s\n", f, NR, $0; bad = 1; next }
        $1 in seen { printf "  harness %s line %d: duplicate key %s\n", f, NR, $1; bad = 1; next }
        { seen[$1] = 1 }
        END { exit bad }
    ' "$1"
}

# lsan_harness <golden passed> <golden failed> <runtime passed> <runtime failed> <run.sh present 0|1> [<run.sh exit> [<golden exit>]]:
# `  harness ...` lines when the cell cannot prove leak detection ran (a failed golden or runtime case, no runner, no program at
# all, a golden runner or run.sh with no result line, a runner exit other than 0 or 1 or a signal death); returns 1. The exits default to 0.
lsan_harness() {
    local bad=0
    case ${7:-0} in 0|1) ;; *) echo "  harness: the golden runner exited ${7}"; bad=1 ;; esac
    case ${6:-0} in 0|1) ;; *) echo "  harness: runtime/tests/run.sh exited ${6}"; bad=1 ;; esac
    [ $(($1 + $2)) != 0 ] || { echo "  harness: the golden runner printed no result line"; bad=1; }
    [ "$5" != 1 ] || [ $(($3 + $4)) != 0 ] || { echo "  harness: runtime/tests/run.sh printed no result line"; bad=1; }
    [ "$2" = 0 ] || { echo "  harness: $2 golden case(s) failed or timed out"; bad=1; }
    [ "$5" = 1 ] || { echo "  harness: the runtime runner is missing"; bad=1; }
    [ "$4" = 0 ] || { echo "  harness: $4 runtime test(s) failed"; bad=1; }
    [ $(($1 + $2 + $3 + $4)) != 0 ] || { echo "  harness: no program ran"; bad=1; }
    return $bad
}

# A `# skip <key>` comment line in the ratchet names a key that compare, update and the leaking count ignore (a stress case whose
# bytes are a runtime memory ceiling, not a leak); lsan_update keeps the comment and never writes a row for it.
# lsan_compare <ratchet file> <leaks file> [complete]: `  leak <key>: <N> bytes (ratchet <R>)` for a key over its row (no row is 0),
# `  lower ...` for one under it, sorted. A row with no report is `lower ... 0 bytes` only when complete (default 1): in a partial
# or failed run its program may not have run.
lsan_compare() {
    awk -F'\t' -v complete="${3:-1}" '
        FILENAME == ARGV[1] { if ($0 ~ /^# skip /) skip[substr($0, 8)] = 1; else if ($0 !~ /^#/ && NF >= 2) old[$1] = $2; next }
        $1 in skip { next }
        { r = ($1 in old) ? old[$1] : 0; seen[$1] = 1
          if ($2 + 0 > r + 0) printf "  leak %s: %.0f bytes (ratchet %.0f)\n", $1, $2, r
          else if ($2 + 0 < r + 0) printf "  lower %s: %.0f bytes (ratchet %.0f)\n", $1, $2, r }
        END { if (complete == 1) for (k in old) if (!(k in seen) && !(k in skip) && old[k] + 0 > 0) printf "  lower %s: 0 bytes (ratchet %.0f)\n", k, old[k] }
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
            FILENAME == ARGV[1] { if ($0 ~ /^# skip /) skip[substr($0, 8)] = 1; else if ($0 !~ /^#/ && NF >= 2) old[$1] = $2; next }
            $1 in skip { next }
            seed == 1 && $2 + 0 > 0 { printf "%s\t%.0f\n", $1, $2; next }
            ($1 in old) && $2 + 0 > 0 { printf "%s\t%.0f\n", $1, ($2 + 0 <= old[$1] + 0) ? $2 : old[$1] }
        ' "$src" "$2" | LC_ALL=C sort
    } > "$1.new" && mv "$1.new" "$1"
}

# lsan_report <log dir> <ratchet file> [update] [complete]: the first line is `leaking <k> keys, <b> bytes; over ratchet <n>`, then
# the leak and lower lines, then the ASan findings. Returns 3 when a key is over its ratchet or there is a finding, else 0; 1
# (harness failure, only `  harness` lines printed) on a malformed ratchet row or a report with an LSan fatal error or no SUMMARY line.
# update=1 (--lsan-update) lowers rows after the comparison; update=2 (--lsan-seed) rewrites the ratchet first, so only
# ASan findings fail a seeding run. Both refuse (no file write, a message) when complete=0 (a failed or unrun case, default 1);
# update=1 also refuses when the run has a leak over its row or an ASan finding.
lsan_report() {
    local dir=$1 ratchet=$2 update=${3:-0} complete=${4:-1} src=$2 over found counts bad fatal refused=
    bad=$(lsan_check_ratchet "$ratchet") || { printf '%s\n' "$bad"; return 1; }
    fatal=$(lsan_fatal "$dir")
    [ -z "$fatal" ] || { printf '%s\n' "$fatal"; return 1; }
    fatal=$(lsan_truncated "$dir")
    [ -z "$fatal" ] || { printf '%s\n' "$fatal"; return 1; }
    lsan_leaks "$dir" > "$dir/leaks.tsv"
    if [ "$update" != 0 ] && [ "$complete" != 1 ]; then
        refused="  update refused: the run has a failed or unrun case, the ratchet is unchanged"; update=0
    fi
    [ "$update" != 2 ] || lsan_update "$ratchet" "$dir/leaks.tsv" 1
    [ -f "$src" ] || src=/dev/null
    counts=$(awk -F'\t' 'FILENAME == ARGV[1] { if ($0 ~ /^# skip /) skip[substr($0, 8)] = 1; next } NF && !($1 in skip) { k++; b += $2 } END { printf "%d keys, %.0f bytes", k, b }' "$src" "$dir/leaks.tsv")
    over=$(lsan_compare "$src" "$dir/leaks.tsv" "$complete")
    found=$(lsan_findings "$dir")
    echo "leaking $counts; over ratchet $(printf '%s\n' "$over" | grep -c '^  leak ')"
    [ -z "$over" ] || printf '%s\n' "$over"
    [ -z "$found" ] || printf '%s\n' "$found"
    if [ "$update" = 1 ]; then
        if [ -n "$found" ] || printf '%s\n' "$over" | grep -q '^  leak '; then
            refused="  update refused: the run has a finding, the ratchet is unchanged"
        else
            lsan_update "$ratchet" "$dir/leaks.tsv"
        fi
    fi
    [ -z "$refused" ] || echo "$refused"
    [ -z "$found" ] && ! printf '%s\n' "$over" | grep -q '^  leak ' || return 3
}

# lsan_path <PATH>: the same list without the Windows directories WSL appends (/mnt/<drive letter>/...).
lsan_path() {
    printf '%s\n' "$1" | tr ':' '\n' | grep -vE '^/mnt/[a-z](/|$)' | paste -sd: -
}

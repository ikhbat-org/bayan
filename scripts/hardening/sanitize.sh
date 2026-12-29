#!/usr/bin/env bash
# Plan 020 step 2 (H4): the golden run/ cases through $BAYAN_EXE, and runtime/tests/run.sh, built through cc-wrap.sh with UBSan
# (pass 1 keeps the toolchain flags, pass 2 also strips -fwrapv) or ASan (no leak check, no stack use-after-return: panics longjmp).
# Each cell runs in tmp/hardening/<cell>/, so the golden runner's child BAYAN_CACHE (tmp/cache below the working directory) is
# fresh per cell. Sanitizer reports go to tmp/hardening/<cell>/log/san.<program>.<pid>; a finding is a report file holding
# `runtime error:` or `ERROR: AddressSanitizer`, and the golden programs are named run_<case>. Prints counts per cell and the
# failing names; full logs are under tmp/hardening/<cell>/log. Exits 0 when it ran, 1 when the harness could not run, 2 on usage, 3 on a leak over its ratchet or an ASan finding (--lsan) or a race (--tsan).
# --tsan: the threaded run/ cases and the runtime tests with -fsanitize=thread; exits 3 on a report, 1 when a program failed or
# was not checked. The runtime tells TSan each fiber switch, which orders the two fibers, so it judges accesses of different
# threads. sched-seed.c runs without its ASan+UBSan build (TSan cannot be combined with ASan) and is listed as skipped.
# --lsan (plan 035; not in --all; Linux only, elsewhere `lsan: skipped`): the asan flags with the leak check on and
# LSAN_OPTIONS=exitcode=0 (and no scan of stacks and registers, so a stale address hides nothing, Q1418), so a leak writes its report and the golden case still passes. Each report holding `ERROR: LeakSanitizer`
# has a `SUMMARY: ... <N> byte(s) leaked`; N is summed per program (run_<case> is <case>, a runtime test is runtime/<name>) and
# compared with scripts/hardening/lsan-ratchet.tsv ($HARDEN_LSAN_RATCHET): `<key>\t<bytes>` per line, no line is 0, no suppressions.
# Every --lsan run writes the measured per-key bytes (same format, skipped keys included) to tmp/lsan-measured.tsv ($HARDEN_LSAN_MEASURED),
# which the release leak-check job uploads. A `# skip <key>` comment line in the ratchet exempts that key from the comparison and the update.
# A key over its line is a finding, and with --lsan the exit is 3 when any key is over or the cell has an ASan finding (after
# printing everything). --lsan-update rewrites the file with the measured values of the keys that leak, never raising a row;
# --lsan-seed writes every measured key as measured (the deliberate baseline: raising a row is this flag or a hand edit, both
# seen in the diff). Both need the default filter: a partial run would drop the rows of the cases it did not run. Both also
# refuse (a message, no file write) when the run has a failed or unrun case, and --lsan-update when it has any finding (a leak
# over its row or an ASan error), so a row is only lowered or dropped for a program that ran to a normal exit.
# The lsan cell is a harness failure (exit 1, `harness` lines in the output) when a golden or runtime case failed, run.sh is
# missing, no program ran, a report holds `LeakSanitizer has encountered a fatal error`, or a ratchet row is not `<key>\t<bytes>`.
# Without a complete run (--only, or a failure) a row with no report is not printed as lower.
# The parsing and the comparison are in lsan-lib.sh, which sanitize.test.sh sources.
# --leak-shapes [--also <file>] (release 0.5.8; Linux only, elsewhere `leak-shapes: skipped`, exit 0; on Linux a $HARDEN_CC that cannot build and run an ASan program fails, exit 1):
# builds and runs the leak-shape group (golden cases run/leak-shape-*, no runtime tests) under ASan + LSan, failing on any
# ASan report or any leaked byte not matching scripts/hardening/leak-shape-gaps.tsv ($HARDEN_LEAK_SHAPE_GAPS): a case with no
# row must leak 0 bytes, a row (a documented known gap, docs/memory-leaks.md) must match exactly (more or less fails).
# With --also <file> (one `run/<name>` per line), those extra cases are also run under ASan + LSan; each must leak 0 bytes
# unless listed in scripts/hardening/lsan-ratchet.tsv ($HARDEN_LSAN_RATCHET), which sets its byte allowance (lower is allowed).
# Exit 3 on any ASan finding or leak over allowance (or a lower leak-shape gap), 1 when the harness could not run. It cannot be
# combined with another mode or --only. Every cell prints a progress line each 60 s ($HARDEN_PROGRESS_S) while its golden run goes on.
# The real compiler is $HARDEN_CC (default cc). On Linux both runners start under `setarch <arch> -R` (address randomization
# off, $HARDEN_SETARCH, default setarch, skipped when it cannot run): on wp1 WSL (kernel 6.18, gcc 12) 4 of 30 ASan starts of
# path-relative-cases.exe looped on `AddressSanitizer:DEADLYSIGNAL` and wrote 25 GB in 68 min; 0 of 30 with -R (2026-11-27). Each runner
# also runs under `ulimit -f` ($HARDEN_FSIZE blocks of 512 bytes, default 2000000, about 1 GB), so a loop stops at SIGXFSZ. Overrides
# for the tests: $HARDEN_DIR (default tmp/hardening), $HARDEN_RUNSH (default runtime/tests/run.sh).
# --tools [--lsan-update|--lsan-seed]: builds and smoke-tests `bayan`, `bayan-lsp`, and `bayan-mcp` through cc-wrap.sh with
# ASan (and LSan on Linux). Any build/smoke failure exits 1; any ASan error exits 3. On Linux, per-tool LSan bytes are written
# to tmp/tools-lsan-measured.tsv ($HARDEN_TOOLS_LSAN_MEASURED) and compared against scripts/hardening/tools-lsan-ratchet.tsv
# ($HARDEN_TOOLS_LSAN_RATCHET) when present (or created with --lsan-seed).
usage() { echo "usage: BAYAN_EXE=<driver> $0 --ubsan|--asan|--tsan|--lsan [--lsan-update|--lsan-seed]|--all [--only <case filter>] (default filter run/, --tsan: the threaded run/ cases) | --leak-shapes [--also <file>] | --tools [--lsan-update|--lsan-seed]" >&2; exit 2; }

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
# Plan 033: these cells run with the process memory ceiling off (a run/ case's own env file still sets one).
export BAYAN_MAX_MEMORY=0
wrap="$root/scripts/hardening/cc-wrap.sh"
base="${HARDEN_DIR:-$root/tmp/hardening}"
runsh="${HARDEN_RUNSH:-$root/runtime/tests/run.sh}"
fsize="${HARDEN_FSIZE:-2000000}"
ratchet="${HARDEN_LSAN_RATCHET:-$root/scripts/hardening/lsan-ratchet.tsv}"
measured="${HARDEN_LSAN_MEASURED:-$root/tmp/lsan-measured.tsv}"
tools_ratchet="${HARDEN_TOOLS_LSAN_RATCHET:-$root/scripts/hardening/tools-lsan-ratchet.tsv}"
tools_measured="${HARDEN_TOOLS_LSAN_MEASURED:-$root/tmp/tools-lsan-measured.tsv}"
. "$root/scripts/hardening/lsan-lib.sh"
norand=()
sa="${HARDEN_SETARCH:-setarch}"
if "$sa" "$(uname -m)" -R true >/dev/null 2>&1; then norand=("$sa" "$(uname -m)" -R); fi
[ -n "$BAYAN_EXE" ] || usage
modes=""; only="run/"; update=0; shapes=0; tools=0; onlyset=0; also=""
progress="${HARDEN_PROGRESS_S:-60}"
addmode() { case " $modes " in *" $1 "*) ;; *) modes="$modes $1" ;; esac; }
while [ $# -gt 0 ]; do
    case "$1" in
        --ubsan) addmode ubsan ;;
        --asan) addmode asan ;;
        --lsan) addmode lsan ;;
        --tsan) addmode tsan ;;
        --lsan-update) update=1 ;;
        --lsan-seed) update=2 ;;
        --all) addmode ubsan; addmode asan ;;
        --leak-shapes) shapes=1 ;;
        --tools) tools=1 ;;
        --also) [ $# -ge 2 ] || usage; also=$2; shift ;;
        --only) [ $# -ge 2 ] || usage; only=$2; onlyset=1; shift ;;
        *) usage ;;
    esac
    shift
done
[ -z "$also" ] || [ $shapes = 1 ] || usage
only_args=(--only "$only")
if [ $tools = 1 ]; then
    [ -z "$modes" ] && [ $shapes = 0 ] && [ $onlyset = 0 ] || usage
    modes=" tools"
fi
if [ $shapes = 1 ]; then
    [ -z "$modes" ] && [ $update = 0 ] && [ $onlyset = 0 ] || usage
    if [ "$(uname -s)" != Linux ]; then echo "leak-shapes: skipped (LeakSanitizer needs Linux)"; exit 0; fi
    probe=$(mktemp -d "${TMPDIR:-/tmp}/leak-shapes-probe.XXXXXX") || exit 1
    printf 'int main(void) { return 0; }\n' > "$probe/p.c"
    # the probe runs like the runners (setarch -R, a file-size cap, a time cap): on wp1 WSL (kernel 6.18) the bare probe looped
    # on `AddressSanitizer:DEADLYSIGNAL` for 26 min and wrote 17.6 GB of log (2026-12-19)
    pre=(); setarch_bin=${HARDEN_SETARCH:-setarch}
    "$setarch_bin" "$(uname -m)" -R true 2>/dev/null && pre=("$setarch_bin" "$(uname -m)" -R)
    if ! ${HARDEN_CC:-cc} -fsanitize=address -o "$probe/p" "$probe/p.c" >"$probe/log" 2>&1 \
        || ! (ulimit -f 20000; timeout 30 "${pre[@]}" "$probe/p" >>"$probe/log" 2>&1); then
        # a failure, not a skip: the release and landing gates read only the exit code, and would pass with nothing run
        echo "leak-shapes: FAILED (${HARDEN_CC:-cc} cannot build or run an ASan program; nothing was checked)"
        head -c 2000 "$probe/log" | sed 's/^/  /'
        rm -rf "$probe"; exit 1
    fi
    rm -rf "$probe"
    modes=" lsan"; only="run/leak-shape-"; only_args=(--only "run/leak-shape-")
    lsan_ratchet="$ratchet"
    ratchet="${HARDEN_LEAK_SHAPE_GAPS:-$root/scripts/hardening/leak-shape-gaps.tsv}"
    if [ -n "$also" ]; then
        [ -f "$also" ] || { echo "sanitize: --also file not found: $also" >&2; exit 2; }
        mkdir -p "$base"
        merged="$base/leak-shapes-ratchet.tsv"
        if [ -f "$ratchet" ]; then cp "$ratchet" "$merged"; else : > "$merged"; fi
        while IFS= read -r line; do
            case "$line" in (""|\#*) continue ;; (run/leak-shape-*) continue ;; esac
            # `--only` matches by substring, so run/<name> also selects run/<name>-*: their ratchet rows come along
            only_args+=(--only "$line")
            key=${line#run/}
            if [ -f "$lsan_ratchet" ]; then
                awk -F'\t' -v k="$key" '
                    index($0, "# skip " k) == 1 { print; next }
                    !/^#/ && NF >= 2 && index($1, k) == 1 { print; next }
                ' "$lsan_ratchet" >> "$merged"
            fi
        done < "$also"
        ratchet="$merged"
    fi
    measured="$base/leak-shapes-measured.tsv"
    runsh=""
fi
[ -n "$modes" ] || usage
# --tsan (Q1439, the race gate of docs/RELEASING.md) alone runs, without --only, the run/ cases whose sources name a thread or a
# value shared between threads. It is not combined with another mode, which would take its narrower selection.
case "$modes" in *tsan*)
    [ "$modes" = " tsan" ] || usage
    if [ $onlyset = 0 ]; then
        only_args=()
        for c in $(cd "$root/tests/cases" && grep -rlE --include='*.byn' 'workers: *\.|Channel(<|\.)|Arc[<(]|Atomic[<(]|Mutex[<(]|CancelSource|Io\.Hosted|@threadLocal' run | sed -E 's#^run/([^/]*).*#\1#; s#\.byn$##' | sort -u); do
            only_args+=(--only "run/$c")
        done
        [ ${#only_args[@]} -gt 0 ] || { echo "sanitize: --tsan found no threaded run/ case" >&2; exit 1; }
    fi ;;
esac
case "$modes" in *lsan*|*tools*) ;; *) [ $update = 0 ] || usage ;; esac
if [ $update != 0 ] && [ "$only" != "run/" ]; then
    echo "sanitize: --lsan-update and --lsan-seed rewrite the whole ratchet, so they need the default filter (got --only $only)" >&2; exit 2
fi
[ -x "$BAYAN_EXE" ] || { echo "sanitize: BAYAN_EXE ($BAYAN_EXE) is not an executable: build the driver first" >&2; exit 1; }
command -v ${HARDEN_CC:-cc} >/dev/null 2>&1 || { echo "sanitize: no C compiler ${HARDEN_CC:-cc} (set HARDEN_CC)" >&2; exit 1; }
case "$BAYAN_EXE" in /*) ;; *) BAYAN_EXE="$PWD/$BAYAN_EXE" ;; esac
export BAYAN_EXE

harness=0; lsan_rc=0; race_rc=0
# cell <name> <extra flags> <stripped flags> <sanitizer options variable> <options> [<NAME=value for a second options variable>]
cell() {
    local name=$1 dir="$base/$1"
    rm -rf "$dir"; mkdir -p "$dir/log" "$dir/cache"
    local opts="$5:log_path=$dir/log/san:log_exe_name=1"
    (cd "$dir" && ulimit -f "$fsize" && exec ${norand[@]+"${norand[@]}"} env BAYAN_CC="$wrap" HARDEN_CFLAGS="$2" HARDEN_STRIP="$3" BAYAN_CACHE="$dir/cache" "$4=$opts" ${6:+"$6"} \
        "$BAYAN_EXE" test "$root/tests/cases" "${only_args[@]}" --jobs 4) >"$dir/log/golden.txt" 2>&1 &
    local job=$! started=$SECONDS
    # a progress line every $progress seconds while the golden run goes on (it can take an hour over run/)
    while kill -0 "$job" 2>/dev/null; do
        local waited=0
        while [ $waited -lt "$progress" ] && kill -0 "$job" 2>/dev/null; do sleep 1; waited=$((waited + 1)); done
        kill -0 "$job" 2>/dev/null || break
        echo "$name: running $((SECONDS - started))s, $(grep -c '^passed \|^failed \|^timed out ' "$dir/log/golden.txt") cases done"
    done
    wait "$job"
    local rc=$?
    local gp gf
    gp=$(grep -c '^passed ' "$dir/log/golden.txt")
    gf=$(grep -c '^failed \|^timed out ' "$dir/log/golden.txt")
    if [ "$gp" = 0 ] && [ "$gf" = 0 ] && [ $rc != 0 ]; then
        echo "$name: the golden runner did not run (exit $rc), see $dir/log/golden.txt"; tail -n 3 "$dir/log/golden.txt"
        harness=1
    fi
    local rt="runtime skipped ($runsh missing)" rp=0 rf=0 rrc=0
    if [ -n "$runsh" ] && [ -f "$runsh" ]; then
        (ulimit -f "$fsize" && exec ${norand[@]+"${norand[@]}"} env CC="$wrap" HARDEN_CFLAGS="$2" HARDEN_STRIP="$3" "$4=$opts" ${6:+"$6"} bash "$runsh") >"$dir/log/runtime.txt" 2>&1
        rrc=$?
        rp=$(grep -c '^ok ' "$dir/log/runtime.txt")
        rf=$(grep -c '^FAIL ' "$dir/log/runtime.txt")
        rt="runtime $rp ok, $rf failed"
    fi
    if [ "$name" = lsan ] || [ "$name" = leak-shapes ]; then
        local out hz complete=1 have=0 rc2=0
        [ -f "$runsh" ] && have=1
        [ $shapes = 0 ] || { have=1; rp=1; rt="no runtime tests"; }
        hz=$(lsan_harness "$gp" "$gf" "$rp" "$rf" "$have" "$rrc" "$rc") || { complete=0; harness=1; }
        [ "$only" = "run/" ] || [ $shapes = 1 ] || complete=0
        out=$(lsan_report "$dir/log" "$ratchet" "$update" "$complete") || rc2=$?
        [ ! -f "$dir/log/leaks.tsv" ] || { mkdir -p "$(dirname "$measured")"; cp "$dir/log/leaks.tsv" "$measured"; }
        [ $rc2 = 0 ] || { [ $rc2 = 1 ] && harness=1 || lsan_rc=3; }
        # a known gap leaks exactly its row: one under it (fixed, or leaking less) fails too, so the row and the doc follow
        if [ $shapes = 1 ] && printf '%s\n' "$out" | grep -q '^  lower leak-shape-'; then lsan_rc=3; fi
        echo "$name: golden $gp passed, $gf failed; $rt; $(printf '%s\n' "$out" | head -n 1)"
        [ -z "$hz" ] || printf '%s\n' "$hz"
        printf '%s\n' "$out" | tail -n +2
        sed -nE "s/^(failed|timed out) /  golden \1 /p" "$dir/log/golden.txt"
        sed -n 's/^FAIL \([^:]*\).*/  runtime failed \1/p' "$dir/log/runtime.txt" 2>/dev/null
        return
    fi
    if [ "$name" = tsan ]; then
        # a finding is a report with a WARNING (a data race, or another misuse TSan names); a FATAL one means TSan did not run.
        # A failed or unrun program was not checked, so it fails the gate too.
        local races fatal n=0
        races=$(grep -l 'WARNING: ThreadSanitizer' "$dir"/log/san.* 2>/dev/null)
        fatal=$(grep -l 'FATAL: ThreadSanitizer' "$dir"/log/san.* 2>/dev/null)
        [ -z "$races" ] || { n=$(printf '%s\n' "$races" | wc -l | tr -d ' '); race_rc=3; }
        echo "$name: golden $gp passed, $gf failed; $rt; findings $n"
        for f in $races; do
            local prog=${f##*/san.}; prog=${prog%.*}
            echo "  finding ${prog#run_}: $(grep -m1 'WARNING: ThreadSanitizer' "$f" | cut -c1-160)"
        done
        for f in $fatal; do
            local prog=${f##*/san.}; prog=${prog%.*}
            echo "  harness ${prog#run_}: $(grep -m1 'FATAL: ThreadSanitizer' "$f" | cut -c1-160)"
        done
        [ -z "$fatal" ] && [ "$gf" = 0 ] && [ "$rf" = 0 ] && [ "$gp" != 0 ] || harness=1
        sed -nE "s/^(failed|timed out) /  golden \1 /p" "$dir/log/golden.txt"
        sed -n 's/^FAIL \([^:]*\).*/  runtime failed \1/p' "$dir/log/runtime.txt" 2>/dev/null
        sed -n 's/^skip \(sched-seed[^:]*\): /  runtime skipped \1: /p' "$dir/log/runtime.txt" 2>/dev/null
        return
    fi
    local reports
    reports=$(grep -lE 'runtime error:|ERROR: AddressSanitizer' "$dir"/log/san.* 2>/dev/null)
    local findings=0
    [ -z "$reports" ] || findings=$(printf '%s\n' "$reports" | wc -l | tr -d ' ')
    echo "$name: golden $gp passed, $gf failed; $rt; findings $findings"
    for f in $reports; do
        local prog=${f##*/san.}; prog=${prog%.*}
        echo "  finding ${prog#run_}: $(grep -m1 -E 'runtime error:|ERROR: AddressSanitizer' "$f" | cut -c1-160)"
    done
    sed -nE "s/^(failed|timed out) /  golden \1 /p" "$dir/log/golden.txt"
    sed -n 's/^FAIL \([^:]*\).*/  runtime failed \1/p' "$dir/log/runtime.txt" 2>/dev/null
}

# tools_cell: builds and smoke-runs `bayan`, `bayan-lsp`, and `bayan-mcp` with ASan (and LSan on Linux).
tools_cell() {
    local dir="$base/tools" os
    os=$(uname -s)
    if [ "$os" = Linux ]; then
        local probe pre=() setarch_bin=${HARDEN_SETARCH:-setarch}
        probe=$(mktemp -d "${TMPDIR:-/tmp}/tools-asan-probe.XXXXXX") || { harness=1; return; }
        printf 'int main(void) { return 0; }\n' > "$probe/p.c"
        "$setarch_bin" "$(uname -m)" -R true 2>/dev/null && pre=("$setarch_bin" "$(uname -m)" -R)
        if ! ${HARDEN_CC:-cc} -fsanitize=address -o "$probe/p" "$probe/p.c" >"$probe/log" 2>&1 \
            || ! (ulimit -f 20000; timeout 30 "${pre[@]}" "$probe/p" >>"$probe/log" 2>&1); then
            echo "tools: FAILED (${HARDEN_CC:-cc} cannot build or run an ASan program; nothing was checked)"
            head -c 2000 "$probe/log" | sed 's/^/  /'
            rm -rf "$probe"; harness=1; return
        fi
        rm -rf "$probe"
    fi
    rm -rf "$dir"; mkdir -p "$dir/log" "$dir/bin" "$dir/cache"
    local detect=0
    [ "$os" = Linux ] && detect=1
    local asan_opts="detect_leaks=$detect:detect_stack_use_after_return=0:abort_on_error=0:log_path=$dir/log/san:log_exe_name=1"
    local lsan_opts="exitcode=0:use_stacks=0:use_registers=0"
    local built=0 smoked=0 total=3

    # Build bayan, bayan-lsp, and bayan-mcp through cc-wrap.sh with -fsanitize=address.
    local spec name pkg entry
    for spec in \
        "bayan:$root/src:$root/src/driver" \
        "bayan-lsp:$root/editors/language-server/src:$root/editors/language-server/src/app" \
        "bayan-mcp:$root/tools/mcp/src:$root/tools/mcp/src/app"; do
        name=${spec%%:*}; local rest=${spec#*:}; pkg=${rest%%:*}; entry=${rest#*:}
        if (cd "$root" && env BAYAN_CC="$wrap" HARDEN_CFLAGS="-fsanitize=address" HARDEN_STRIP="" BAYAN_CACHE="$dir/cache" \
            "$BAYAN_EXE" build --mode safe --package "$pkg" -o "$dir/bin/$name" "$entry") >"$dir/log/build-$name.txt" 2>&1; then
            built=$((built + 1))
        else
            echo "  harness build $name: failed (see $dir/log/build-$name.txt)"
            tail -n 3 "$dir/log/build-$name.txt" | sed 's/^/    /'
            harness=1
        fi
    done

    # Deterministic smoke payloads for LSP (`bayan lsp` and `bayan-lsp`) and MCP (`bayan-mcp`).
    _lsp_frame() { printf 'Content-Length: %d\r\n\r\n%s' "${#1}" "$1"; }
    local init='{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}'
    local inited='{"jsonrpc":"2.0","method":"initialized","params":{}}'
    local open='{"jsonrpc":"2.0","method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///tmp/smoke.byn","languageId":"bayan","version":1,"text":"void main() {\n    let x = 1\n}\n"}}}'
    local change='{"jsonrpc":"2.0","method":"textDocument/didChange","params":{"textDocument":{"uri":"file:///tmp/smoke.byn","version":2},"contentChanges":[{"text":"void main() {\n    let x = 2\n}\n"}]}}'
    local close='{"jsonrpc":"2.0","method":"textDocument/didClose","params":{"textDocument":{"uri":"file:///tmp/smoke.byn"}}}'
    local shut='{"jsonrpc":"2.0","id":2,"method":"shutdown"}'
    local ex='{"jsonrpc":"2.0","method":"exit"}'
    { _lsp_frame "$init"; _lsp_frame "$inited"; _lsp_frame "$open"; _lsp_frame "$change"; _lsp_frame "$close"; _lsp_frame "$shut"; _lsp_frame "$ex"; } >"$dir/lsp.in"
    local meta='"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}'
    {
        printf '{"jsonrpc":"2.0","id":1,"method":"server/discover","params":{%s}}\n' "$meta"
        printf '{"jsonrpc":"2.0","id":2,"method":"tools/list","params":{%s}}\n' "$meta"
        printf '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{%s,"name":"explain","arguments":{"code":"BYN1005"}}}\n' "$meta"
    } >"$dir/mcp.in"

    if [ -x "$dir/bin/bayan" ]; then
        if (cd "$dir" && ulimit -f "$fsize" && ${norand[@]+"${norand[@]}"} env "ASAN_OPTIONS=$asan_opts" "LSAN_OPTIONS=$lsan_opts" "$dir/bin/bayan" --version \
            && ${norand[@]+"${norand[@]}"} env "ASAN_OPTIONS=$asan_opts" "LSAN_OPTIONS=$lsan_opts" "$dir/bin/bayan" explain BYN1005 \
            && ${norand[@]+"${norand[@]}"} env "ASAN_OPTIONS=$asan_opts" "LSAN_OPTIONS=$lsan_opts" "$dir/bin/bayan" lsp < "$dir/lsp.in") >"$dir/log/smoke-bayan.txt" 2>&1; then
            smoked=$((smoked + 1))
        else
            echo "  harness smoke bayan: exited non-zero (see $dir/log/smoke-bayan.txt)"
            harness=1
        fi
    fi
    if [ -x "$dir/bin/bayan-lsp" ]; then
        if (cd "$dir" && ulimit -f "$fsize" && ${norand[@]+"${norand[@]}"} env "ASAN_OPTIONS=$asan_opts" "LSAN_OPTIONS=$lsan_opts" "$dir/bin/bayan-lsp" < "$dir/lsp.in") >"$dir/log/smoke-bayan-lsp.txt" 2>&1; then
            smoked=$((smoked + 1))
        else
            echo "  harness smoke bayan-lsp: exited non-zero (see $dir/log/smoke-bayan-lsp.txt)"
            harness=1
        fi
    fi
    if [ -x "$dir/bin/bayan-mcp" ]; then
        if (cd "$dir" && ulimit -f "$fsize" && ${norand[@]+"${norand[@]}"} env BAYAN_EXE="$BAYAN_EXE" "ASAN_OPTIONS=$asan_opts" "LSAN_OPTIONS=$lsan_opts" "$dir/bin/bayan-mcp" < "$dir/mcp.in") >"$dir/log/smoke-bayan-mcp.txt" 2>&1; then
            smoked=$((smoked + 1))
        else
            echo "  harness smoke bayan-mcp: exited non-zero (see $dir/log/smoke-bayan-mcp.txt)"
            harness=1
        fi
    fi

    local complete=1
    [ "$built" = "$total" ] && [ "$smoked" = "$total" ] || complete=0
    if [ "$os" = Linux ]; then
        if [ -f "$tools_ratchet" ] || [ "$update" != 0 ]; then
            local out rc2=0
            out=$(lsan_report "$dir/log" "$tools_ratchet" "$update" "$complete") || rc2=$?
            [ ! -f "$dir/log/leaks.tsv" ] || { mkdir -p "$(dirname "$tools_measured")"; cp "$dir/log/leaks.tsv" "$tools_measured"; }
            [ $rc2 = 0 ] || { [ $rc2 = 1 ] && harness=1 || lsan_rc=3; }
            echo "tools: built $built/$total, smoke $smoked/$total; $(printf '%s\n' "$out" | head -n 1)"
            printf '%s\n' "$out" | tail -n +2
        else
            local fatal found counts
            fatal=$(lsan_fatal "$dir/log")
            [ -z "$fatal" ] || { harness=1; printf '%s\n' "$fatal"; }
            fatal=$(lsan_truncated "$dir/log")
            [ -z "$fatal" ] || { harness=1; printf '%s\n' "$fatal"; }
            lsan_leaks "$dir/log" > "$dir/log/leaks.tsv"
            mkdir -p "$(dirname "$tools_measured")"; cp "$dir/log/leaks.tsv" "$tools_measured"
            found=$(lsan_findings "$dir/log")
            [ -z "$found" ] || lsan_rc=3
            counts=$(awk -F'\t' 'NF { k++; b += $2 } END { printf "%d keys, %.0f bytes", k + 0, b + 0 }' "$dir/log/leaks.tsv")
            echo "tools: built $built/$total, smoke $smoked/$total; leaking $counts (unratcheted); findings $([ -z "$found" ] && echo 0 || printf '%s\n' "$found" | wc -l | tr -d ' ')"
            [ -z "$found" ] || printf '%s\n' "$found"
        fi
    else
        local found
        found=$(lsan_findings "$dir/log")
        local n=0
        [ -z "$found" ] || { n=$(printf '%s\n' "$found" | wc -l | tr -d ' '); lsan_rc=3; }
        echo "tools: built $built/$total, smoke $smoked/$total; findings $n (LSan needs Linux)"
        [ -z "$found" ] || printf '%s\n' "$found"
    fi
}

for m in $modes; do
    case $m in
        tools)
            tools_cell ;;
        ubsan)
            cell ubsan-wrapv "-fsanitize=undefined -fno-sanitize-recover=undefined" "" UBSAN_OPTIONS print_stacktrace=1
            cell ubsan-nowrapv "-fsanitize=undefined -fno-sanitize-recover=undefined" "-fwrapv" UBSAN_OPTIONS print_stacktrace=1 ;;
        tsan)
            cell tsan "-fsanitize=thread -g" "" TSAN_OPTIONS exitcode=0:halt_on_error=0 \
                "BAYAN_RT_NO_ASAN=TSan cannot be combined with ASan" ;;
        asan)
            cell asan "-fsanitize=address" "" ASAN_OPTIONS detect_leaks=0:detect_stack_use_after_return=0:abort_on_error=0 ;;
        lsan)
            if [ "$(uname -s)" != Linux ]; then echo "lsan: skipped (LeakSanitizer needs Linux)"; continue; fi
            lname=lsan; [ $shapes = 0 ] || lname=leak-shapes
            # run/env-get leaks the bytes of PATH; WSL appends the Windows one (2.4 KB on wp1), which grows with each install there
            PATH=$(lsan_path "$PATH")
            cell $lname "-fsanitize=address" "" ASAN_OPTIONS detect_leaks=1:detect_stack_use_after_return=0:abort_on_error=0 LSAN_OPTIONS=exitcode=0:use_stacks=0:use_registers=0 ;;
    esac
done
[ $race_rc = 0 ] || exit 3
[ $harness = 0 ] || exit 1
[ $lsan_rc = 0 ] || exit 3
exit 0

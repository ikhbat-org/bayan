# Bayān → Lawh, 2026-12-18: reply on Harf, on-device AI and the app API

Status: record, 2026-12-18 (reply sent to Lawh)
Release: unscheduled
Sources: `ikhbat.org/handoff/lawh-bayan-2026-12-18-harf/README.md`, `ikhbat.org/coordination.md:13`, `docs/bayan-spec.md`

Answers `ikhbat.org/handoff/lawh-bayan-2026-12-18-harf/README.md` and the coordination-board ask of 2026-12-18 (exclusive
rename, swap, NFC/NFD, case folding, volume case sensitivity; `ikhbat.org/coordination.md:13`). Evidence is cited at
this branch's HEAD (after the 0.5.7 cut). API sketches are proposals: nothing here is in the spec until a revision lands.
Versions: 0.5.8 already holds `bayan cc` phase A (spec 034), the per-module C cache, Q1379 (C function pointers), the
particles revision, plan 024 and the leak-free plan part 1 (decision 032 items 1, 2, 6, 7;
`docs/plans/2026-12-18-058-leak-free-plan.md`); plan 057–060 row L6 already puts a "run-loop bridge" in 0.5.8
(`docs/plans/2026-12-16-057-060-lawh-bayancc-filc-roadmap.md:20`).

## Harf must-haves

| # | Ask | (a) Today | (b) Bayān would add | (c) Windows | (d) Size, version | (e) Spec questions |
|---|---|---|---|---|---|---|
| 1 | Restore hook that always runs | Normal return and `fails` out of `main`: `defer` in `main` runs (spec §7.6, `docs/bayan-spec.md:1293-1295`). Panic: only `defer panicking` of the panicking fiber and `Panic.handler` run (`:1300`, `:1311-1319`; runtime `runtime/bayan-rt.c:229-246`), and their bodies are `uses console` only, so no `tcsetattr` (`:1301`, `:1318`). SIGINT/TERM/HUP/QUIT: default disposition kills the process with nothing run; the runtime installs its own handler only while a child runs, to forward and re-raise (`runtime/bayan-rt.c:7208`, `:7276-7287`, `:7291-7304`). | `Process.cleanup = restoreTerminal`: a process-wide hook, the `Panic.handler` pattern (noun for the role, first statements of the entry method, at most once, libraries cannot set it; `src/semantics/binder3.byn:1218`). `type ProcessCleanup = () -> void` with panic-handler body rules (no `alloc`, no `suspend`, no `try`) **plus** `unsafe` `extern c` calls and unbuffered `Io.stderr.write`. Runs exactly once, on: return from `main` (after `main`'s `defer`s, before the final flush); `fails` out of `main`; panic (after `Panic.handler`, before the trace's `abort()`); SIGINT, SIGTERM, SIGHUP, SIGQUIT not taken by `Signals` (#3), then re-raise as today. | `SetConsoleCtrlHandler` for CTRL_C/BREAK/CLOSE/LOGOFF/SHUTDOWN runs it on the handler thread, then `ExitProcess(0xC000013A)`; `atexit` and the panic path as POSIX. Console mode (`SetConsoleMode`) restore is then Lawh's hook body. | M; **0.5.8** | Q-a: run the hook inside the signal handler (async-signal-safe body: only `extern c` and raw writes) or on a `sigwait` thread (any code, but races the main thread)? Default: in the handler, body restricted as above. Q-b: name `Process.cleanup` vs `Exit.handler`. Q-c: does `abort()` from C (no Bayān panic) run it? Default: no. |
| 2 | stdin as an evented source | **Exists.** `Io.stdin.read(to:)` and `readLine(max:)` park only the reading fiber under `Io.Evented` (spec §13.7, `docs/bayan-spec.md:1897`; §15.1 `:2102`). POSIX: `poll` on fd 0 through the loop, no `O_NONBLOCK` (`runtime/bayan-rt.c:12149-12172`, `byn_loop_wait_fds` `:9516`). Windows: a reader thread with a cancel flag (`:11962-12043`). Timeout today: `scope(timeout: 30ms) { … }` cancels the parked read (§13.2). Keys, timers and resize share one loop by fibers sending into one `Channel<Event>` (§13.6, `sender.share()`). | Nothing new for the loop. Pin with goldens: a `scope(timeout:)`-canceled `Io.stdin.read(to:)` loses no bytes (POSIX cancels before `read`; Windows keeps them in the read-ahead). Optional later: `receiver.receive(until: Uptime)` returning `ReceiveResult<T>` (`item(T)`, `timedOut`, `closed`), so an ESC-sequence timeout needs no scope. | Bytes via the reader thread work with `ENABLE_VIRTUAL_TERMINAL_INPUT`; `WINDOW_BUFFER_SIZE_EVENT` needs `ReadConsoleInputW`, which Lawh keeps doing itself (blocking C → see #4, or a `PostKey` thread). | S (goldens + doc example); **0.5.8** | Q-d: `receive(until:)` shape (union result vs `T?` + `timedOut` flag). Default: not added until a second consumer needs it. |
| 3 | Signals as events | No user signal API (research `docs/research/2026-12-17-coding-harness-in-bayan.md:172`). The runtime uses SIGCHLD with a self-pipe for children (`runtime/bayan-rt.c:9541-9556`) and forwards INT/TERM/HUP/QUIT to child groups (`:7208`). | `var signals = Signals.open([.resize, .stop, .resume, .interrupt, .terminate, .hangup], capacity: 16)` (`uses process, alloc`, `fails IoError`) → `unique SignalReceiver`; `signals.receive()` (`uses suspend`) → `Signal?`. `union Signal { resize, stop, resume, interrupt, terminate, hangup, quit }`. While open, listed signals do not kill: the handler writes the number to a self-pipe parked in the loop (as SIGCHLD does). `.stop` is SIGTSTP: the app restores, then calls `Signals.stopNow()` (raises SIGSTOP); SIGCONT arrives as `.resume`. Dropping the receiver restores the previous dispositions. Coalesces repeats (one pending `.resize`). Child forwarding of `byn_forward_handler` still runs first for INT/TERM/HUP/QUIT. | `.interrupt` = CTRL_C/BREAK, `.terminate` = CLOSE/LOGOFF/SHUTDOWN via `SetConsoleCtrlHandler` posted to the IOCP; `.resize`, `.stop`, `.resume`, `.hangup` never arrive (documented; Lawh reads `WINDOW_BUFFER_SIZE_EVENT`). Windows kills the process ~5 s after CTRL_CLOSE returns: the cleanup hook must run in that time. | M; **0.5.8** | Q-e: new `Signals` type vs `Io.signals(…)`. Default `Signals`, effect `process` (no new effect, list is closed, `:1985-1997`). Q-f: fixed set vs any number. Default: the fixed union, no `SIGUSR*`. Q-g: two receivers for one signal: refused (`IoError.alreadyExists`). |

## Lawh can do itself

termios, `TIOCGWINSZ`, `isatty`, `SetConsoleMode`, `ReadConsoleInputW` through `extern c` plus `comptime if` over the
target (spec 031, 0.5.5): yes, keep them in Lawh; Bayān does not plan a terminal module before 0.6. Width and grapheme
tables: `s.graphemes` and `std.text` are spec'd but "not in 0.5" (`docs/bayan-spec.md:214`, `:2323`); when `std.text`
lands we would rather generate from Lawh's `width.byn`/`graphemes.byn` than write a second copy (proposed question Q-h:
upstream Lawh's tables into `std.text`, with Lawh's tests).

## On-device AI and language servers

| # | Ask | (a) Today | (b) Bayān would add | (c) Windows | (d) Size, version | (e) Spec questions |
|---|---|---|---|---|---|---|
| 4 | Blocking C off the UI fiber | **Partly exists.** `scope(workers: .compute) { spawn eval(…) }` runs the call on a compute-pool thread (0.5.3, spec §13.2 `workers:` row; §13.9), so the UI worker keeps running as long as the UI fiber is not the one inside that scope: run inference from a sibling fiber that owns the scope and reports on a channel. `@blocking` parses (`src/parser/decls.byn:92`) but runs inline; the blocking pool is phase 3 (`docs/bayan-spec.md:1787`, `docs/bayan-concurrency.md:268-288`). | Phase 3 as designed: `@blocking c_int llama_decode(LlamaCtx* ctx, LlamaBatch batch)` in `extern c` runs on the `blocking:` pool (`package.byn` `workers:`), the caller fiber parks, others run; a cancel waits for the call to return (no thread kill). Until then: document the compute-scope pattern with a golden. | Same pool on Windows threads; nothing OS-specific. | M (pool) / S (pattern doc); pattern **0.5.8 doc**, pool **0.5.9** | Q-i: is a `T*` (C handle) sendable to a compute or blocking thread? Default: only inside a `struct unique` marked sendable by its author (`unsafe because`). Q-j: `@blocking` call outside a fiber (`Io.Blocking`): runs inline. |
| 5 | Unix domain sockets | None: no `socket` in the runtime; sockets are an unwritten spec (research `:152`). The `net` effect already names Unix sockets and named pipes (`docs/bayan-spec.md:1991`). | Confirm: **pipes through `Io.start` are the supported app↔helper route** (backpressure, tree kill on drop, both OSes; tests `tests/cases/run/child-*`). Unix sockets come with the sockets spec: `Net.connect(unix: path)` / `Net.listen(unix: path)` → `unique Stream` with the `ChildReader`/`ChildStdin` read and write shapes, `uses net, suspend`. | AF_UNIX exists since Windows 10 1803; named pipes as the fallback through the same API. | L (sockets spec); **later (0.6+)** | Q-k: one `Stream` type for TCP and Unix, or separate. Default: one. |
| 6 | Read-only `mmap` | Runtime `mmap` only for fiber stacks (`runtime/bayan-rt.c:8674`); files read through `File.read(at:, to:)` (spec `:2104`). | `MappedFile Io.map(path) uses fs, alloc fails IoError` → `unique MappedFile` with `ReadOnlySpan<u8> bytes` borrowing it (§9.4 rule 8: the span cannot outlive the map) and `i64 size`. Read-only, private, whole file; empty file maps to an empty span. | `CreateFileMappingW(PAGE_READONLY)` + `MapViewOfFile`; the file stays open with share-delete. | M; **0.5.9** | Q-l: another process truncating the file gives SIGBUS / `EXCEPTION_IN_PAGE_ERROR`; accept as a documented crash (default) or install a handler that turns it into a panic naming the file. Q-m: `Untrusted<…>` span or not (default: same trust as `File.read`). |
| 7 | `.m` shim from a package | `@link` against a prebuilt library or framework only (§18 `:2677`). `build.addCSource(…)` is in the spec (`:2688`) but not implemented (`src/driver/deps.byn:359`). `bayan cc` (spec 034, `docs/specs/034-bayan-cc/034-spec.md:11-39`) compiles `.m` and is 0.5.8 phase A. | Covered by #9: a `.m` listed in `package.byn` `c:` sources, `os: .macos`, compiled by `bayan cc`. Until then: prebuilt dylib or static lib + `@link`. | `.m` refused for non-macOS targets unless `os: .macos`. | (in #9) | — |
| 8 | Wake the UI loop on child-pipe data | Not built. Spec §18.1 rules 23–24 already design it: `Io.Hosted(by: host)` with `IHost.wake()` and `Io.turn()` (`docs/bayan-spec.md:2787-2794`); the 0.5.7 status line lists it as not built (`:2696`). Loop internals exist: POSIX `poll` + wake pipe (`runtime/bayan-rt.c:9465-9491`), `byn_sched_wake` (`:9726`); Windows IOCP (`:9722`, `:9800`). | Build rules 23–24 as written: `provide io: Io.Hosted(by: appHost) { runApp() }`; Lawh's `IHost.wake` calls `CFRunLoopSourceSignal` + `CFRunLoopWakeUp` (macOS) or `PostMessageW` (Windows); on each wake the AppKit loop calls `Io.turn()`, which runs ready fibers to a budget and never blocks. A runtime helper thread does the OS wait (fds, timers, `byn_sched_wake`) and calls `host.wake()`; nobody polls, the 8 ms timer goes. | Helper thread owns `GetQueuedCompletionStatusEx` and hands packets to the owning worker's queue; `wake` posts a window message. | M–L; **0.5.8** (matches plan L6(b)) | Q-n: may `IHost.wake` run Bayān code on the helper thread? Default: yes, but its body is restricted like a `PostKey` trampoline (no `alloc`, no `suspend`, only `extern c` and atomics). Q-o: `Io.turn()` budget: count of fibers vs time. Default: 1 ms or 64 resumes. |
| 9 | Vendored C in a package | As #7: `@link` only; a dependency adds no C source (`src/driver/deps.byn:359`). | `package.byn` field: `c: CSources { files: ["vendor/tree-sitter/lib/src/lib.c", "glue/fm.m"], include: ["vendor/tree-sitter/lib/include"], defines: ["NDEBUG"], os: … }`, compiled by `bayan cc` with Bayān's target and mode flags into the per-module `.o` cache, linked into the program; dependencies may carry it (dep rev checks then cover the listed files). This replaces the `build.addCSource` sketch, since 0.5 has no build script. | mingw/clang via `bayan cc` per target; `.m` skipped off macOS. | M; **0.5.9** (after `bayan cc` phase A in 0.5.8) | Q-p: manifest field vs `build.addCSource` (spec `:2688`). Default: manifest field, spec line revised. Q-q: are vendored C files hashed into dep-rev and result-cache keys? Default: yes. |

The 0.5.8 leak fixes (strings and lists freed) are tracked in `docs/plans/2026-12-18-058-leak-free-plan.md`; the byte
arena plus open-addressing table stays the right shape for a 1.9M-word index even after them.

## App-API ergonomics

| # | Ask | (a) Today | (b) Bayān would add | (c) Windows | (d) Size, version | (e) Spec questions |
|---|---|---|---|---|---|---|
| 10 | String literal → library type | Only `Symbol` (`docs/bayan-spec.md:256`). | A constructor marked `@literal`: `public Text(@literal string s)`; a non-interpolated literal where `Text` is expected calls it. One per type, no chaining, no interpolated literals. | — | M; **later (0.6, with spec 033 `Text`)** | Q-r: implicit conversions break the "one spelling" rule (`:21`); allow only for literals? Default: literals only. Q-s: name clash with spec 033's `Text`. |
| 11 | Discardable results | Unused non-void value is BYN3201 (`:149`); `let _ =` discards. | `@discardable` on a method or function declaration silences BYN3201 at its call sites; builder methods returning `ref this`-style handles use it. | — | S; **0.5.9** | Q-t: attribute vs builders returning `void` (default: attribute, opt-in per declaration). |
| 12 | `where A : struct` | Used in derivations (`:1747`) but a generic function's constraint parses as a type and fails BYN1003 (`src/parser/codes.byn:98`). | Accept `struct` (and `unique`) as constraint keywords in `where`: a copyable value type, not `unique`, not a `dyn`. | — | S; **0.5.9** | Q-u: exact meaning of `struct` (copyable, no borrow) vs `copy`. Default: copyable and not a borrow. |
| 13 | Enum cases with payloads | **Exists** as `union` cases: `union Action { save; pickTheme(i64 index) }` (§3.12, `:409-430`). Enums stay Java-style constant tables (§3.13, `:446`). | Nothing; if a generic `union` or `switch` on it fails, send the repro. A BYN help line on an enum entry with parameters pointing at `union` (S). | — | S (help line); **0.5.9** | — |
| 14 | Capturing lambdas passed to `ref this` methods | BYN3002 (spec §3.16 `:620`, lambda is a borrow of the frame). The likely cause is the lambda capturing the receiver that the call already lends as `ref`. | Need the repro. Conservative fix: the callee passes the receiver back as a parameter (`ui.column(body: (ref Ui u) => u.button("Save"))`), so the lambda captures nothing aliased; then allow captures of other locals. | — | M; **0.5.9** after a repro | Q-v: allow capture of locals other than the lent receiver (default: yes, read-only). |
| 15 | Scoped lend to callbacks | §18.1 `ScopedKey` exists with an owned handler (`Callbacks.reserve(move handler)`, rule 7, `:2717`; never armed, `:2724`); re-entry check rule 13 (`:2743-2753`). No borrowed handler. | `Callbacks.lend(ref state, as: IAxSource) { ScopedKey<IAxSource> key => unsafe because "AppKit calls back on this thread" { nsAppSendEvent(event, key) } }`: the slot holds a `ref` to `state` for the block only; on exit the slot is released (generation bump), so a key C kept panics `callback on a released registration`. `state` is lent `ref` for the block (body cannot touch it, BYN3220-style). Rule 13 applies unchanged: a `ref this` method re-entered panics; read-only methods may re-enter. | Same for UIA/COM and `DispatchMessageW` on the UI thread. | M; **0.5.9** | Q-w: may the block body itself read `state`? Default: no. Q-x: nested `lend` of the same value: refused at compile time. |

## Coordination-board ask (Dalil batch rename)

| # | Ask | (a) Today | (b) Bayān would add | (c) Windows | (d) Size, version | (e) Spec questions |
|---|---|---|---|---|---|---|
| 16 | Exclusive rename, swap | `Fs.rename(path, to:)` replaces: `rename(2)`, Windows `MoveFileExW(MOVEFILE_REPLACE_EXISTING)` (`src/semantics/builtins.byn:572-579`, `runtime/bayan-rt.c:5625-5656`). | `Fs.rename(path, to: dest, replacing: false)` fails `IoError.alreadyExists` without touching `dest` (macOS `renameatx_np(RENAME_EXCL)`, Linux `renameat2(RENAME_NOREPLACE)`, `IoError.unsupported` where the FS refuses). `Fs.swap(path, with: other)` (macOS `RENAME_SWAP`, Linux `RENAME_EXCHANGE`). | Exclusive: `MoveFileExW` without the flag (atomic on NTFS). Swap: `IoError.unsupported`. | S; **0.5.9** (0.5.8 stretch) | Q-y: `replacing: false` vs `Fs.renameExclusive`. Default: the named option, default `true`. |
| 17 | NFC/NFD, full case folding | Spec'd in the string table, `caseFolded()` and `normalized(as: .nfc / .nfd)` (`docs/bayan-spec.md:2332`, `:2340`), "not in 0.5" (`:214`); not in `src/semantics/builtins.byn`. | `std.text`: `s.normalized(as: .nfc / .nfd)` and `s.caseFolded()` (full folding, CaseFolding.txt C+F), `uses alloc`, tables generated from the UCD like `lib/std/regex/unicode.byn`. | Same code. | M each; **0.5.9** folding, **0.5.9–0.6** normalization | Q-z: pinned Unicode version and its upgrade rule; NFKC deferred. |
| 18 | Volume case sensitivity | None. | `CaseRule Fs.caseRule(of: dir) uses fs fails IoError`, `union CaseRule { sensitive; insensitive; unknown }`. macOS `pathconf(_PC_CASE_SENSITIVE)`; Linux ext4/f2fs casefold flag per directory (`FS_IOC_GETFLAGS`, `FS_CASEFOLD_FL`), else `sensitive`. Per directory, not per volume. | `GetFileInformationByHandleEx(FileCaseSensitiveInfo)` per directory; default `insensitive`. | S; **0.5.9** | Q-aa: a probe (create two names) as fallback? Default: no probe, `unknown`. |

## Proposed 0.5.8 order (tonight)

1. **Restore hook (#1).** Files: `src/semantics/binder3.byn` (accept `Process.cleanup = f` beside `Panic.handler`,
   `:1218`; same first-statement and library checks), `src/semantics/builtins.byn` (`Process` type, `ProcessCleanup`),
   the effect check of its body (panic-handler rules plus `unsafe` extern calls), the C emitter (register at entry),
   `runtime/bayan-rt.{c,h}`: `byn_cleanup_set(void (*)(void))`, `byn_cleanup_run_once()` (atomic flag) called from
   the normal exit path, the `fails`-from-`main` exit, `byn_panic_resume` before `abort()` (`:241-246`), and a new
   fatal-signal handler for INT/TERM/HUP/QUIT that runs it then re-raises (merge with `byn_forward_handler`, `:7276`);
   Windows `SetConsoleCtrlHandler`. Spec: §7.7 text and a diagnostic for a second or misplaced assignment. Goldens
   (`tests/cases/run/`): `process-cleanup-return`, `-fails`, `-panic` (order: `defer panicking`, `Panic.handler`,
   cleanup, trace), `-sigterm` (program sends itself SIGTERM via `extern c kill`, expects the cleanup line and exit
   143), `-once` (panic inside cleanup aborts without a second run); `tests/cases/diag/` for misplacement.
2. **Signals as events (#3).** Files: `src/semantics/builtins.byn` (`Signals.open`, `SignalReceiver.receive`,
   `Signals.stopNow`, `union Signal`), emitter call lowering (`src/emitter/cprint/expr.byn` beside `byn_fs_rename`,
   `:796`), runtime: `byn_signals_open(mask, cap)`, `byn_signals_receive()` parking on a self-pipe through
   `byn_loop_wait_fds` (`:9516`), handler writes one byte per signal (coalesced bitmask), `byn_signals_close()`
   restoring dispositions; interplay with `byn_forward_install` (`:7291`) and the cleanup hook. Windows: ctrl handler
   posts to the IOCP. Goldens: `signals-resize` (self-SIGWINCH, receive `.resize`), `signals-stop-resume`
   (SIGTSTP delivered as `.stop`, no stop without `stopNow`), `signals-drop-restores` (after drop SIGTERM kills, exit
   143), `signals-blocking-io` (`Io.Blocking` receive with nothing pending panics with the §13.1 text), a Windows
   `.interrupt` case under the Windows golden runner.
3. **`Io.Hosted` run-loop bridge (#8).** Files: `src/semantics/builtins.byn` (`Io.Hosted(by:)`, `IHost`, `Io.turn`),
   the `provide io:` lowering (`byn_io_provide_exit` `:10570`), runtime: a hosted scheduler kind, `byn_io_turn()`
   (budgeted run of the ready queue, never `byn_loop_poll` with a timeout), a helper thread that runs the POSIX `poll`
   (`byn_loop_poll` `:9465`, split so the fd set is shared under a lock) or `GetQueuedCompletionStatusEx`, and calls
   the host's `wake`; rule 24 (no every-fiber-parked panic). Goldens: `io-hosted-child-wake` (a host that is a plain C
   `poll` loop on a pipe the `wake` writes; a child prints a line after 200 ms; the fiber reading it runs only via
   `Io.turn`, and the test asserts no turn ran before the wake), `io-hosted-timer`, `io-hosted-no-deadlock-panic`;
   a Lawh smoke test on AppKit outside the golden suite.
4. **Evented stdin pinning (#2) and the compute-scope pattern (#4).** No runtime change. Goldens:
   `io-stdin-timeout-keeps-bytes` (`scope(timeout:)` cancels a parked read, the next read gets the bytes; `.stdin`
   fed late by the runner), `io-stdin-loop-channel` (stdin fiber + timer fiber into one channel),
   `compute-extern-ui-runs` (a sleeping `extern c` call in a `.compute` scope while a sibling fiber keeps ticking).
   Spec: one example in §13.7 for each.

Left for 0.5.9: `@blocking` pool, `Io.map`, package C sources (`.m` included), scoped lend, the four API items,
exclusive rename and swap (first stretch item if 0.5.8 has room), case folding, case rule. Later: sockets (Unix
included), `@literal` constructors, normalization if it slips.

## Proposed questions (not yet in `docs/bayan-questions.md`)

Q-a … Q-aa above, each with its conservative default; the language-design ones for the owner are Q-a (hook in a
signal handler), Q-i (sendable C handles), Q-n (Bayān code on the helper thread), Q-p (manifest C sources vs
`build.addCSource`), Q-r (literal conversions) and Q-t (`@discardable`).

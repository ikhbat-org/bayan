# Research: a coding-agent harness like Pi, written in Bayān

Snapshot: 2026-12-17. Bayān state: `dev` at 0.5.7-dev (`docs/bayan-roadmap.md`, line 3). Research only; nothing was built.

Question (owner): what would it take to write an interactive terminal coding agent like Pi in Bayān: LLM chat over
HTTPS with streaming, tool calls (bash, read, edit, write), sessions and a TUI? How long would it take, and what holds
Bayān back? Hard requirements: the UI never blocks (tools, model streams and child processes run on fibers or threads,
never on the UI path), native code, runs on macOS, Linux and Windows, and knows PowerShell on Windows. The owner prefers
converting an existing open-source harness.

## 1. Summary

**Feasible now for an MVP, with two workarounds; not yet for a polished daily driver.** Bayān already has the hard
part that Pi lacks: colorless fibers, `scope`/`spawn`, channels, cancellation, and streamed child processes with
non-blocking pipes on POSIX and Windows (§13.1–§13.7, shipped in 0.5.1; compute workers in 0.5.3). What it lacks are
the edges: no sockets or TLS, no terminal raw mode or size, no display-width tables, and string reassignment leaks
(Q31) that a long interactive session will hit.

| Target | ETA | What it means |
|---|---|---|
| MVP | **6–9 weeks** | Anthropic Messages plus OpenAI-compatible chat completions, streamed; tools `read`, `write`, `edit`, `bash` (PowerShell on Windows), `ls`, `grep`, `find`; JSONL sessions with resume; inline (main-screen) TUI with a line editor, streaming markdown-lite, Esc/Ctrl+C cancel; macOS, Linux, Windows x64 |
| Daily driver | **+8–12 weeks** (14–21 total) | Differential renderer, multi-line editor with history and paste, compaction, permission prompts, model registry, retries, settings, AGENTS.md cascade, images |
| Pi parity | **30–50 weeks** | Plus OAuth logins, ~40 providers, session tree and branching, extensions, MCP, RPC/print/JSON modes, themes, HTML export, package manager |

Assumptions: one engineer who knows Bayān, working with coding agents; Bayān moves along its roadmap (0.5.7 closures
and FFI callbacks, 0.5.8 run-loop bridge and watchdog, 0.6.0 `Text`); HTTPS goes through a `curl` child process until
`kit.tls` exists (decision Q8, `docs/bayan-library-tiers.md:413`); terminal control goes through a small `extern c`
layer. Each of the ranges widens by 2–4 weeks per compiler bug that blocks the port and has to be fixed in Bayān
first, which is likely: this would be the largest interactive program written in Bayān.

Size reference, Pi 1.10.0 installed (`dist/*.js` line counts, without bundles): `pi-coding-agent` 64.9k lines (core
29.8k, modes 20.8k of which interactive 19.4k, extensions 6.2k), `pi-ai` 23.0k (wire protocols in `dist/api` 12.1k),
`pi-tui` 16.8k, `pi-schema` 4.4k, `pi-mcp` 4.1k, `pi-codemode` 3.3k, `pi-agent-core` 1.4k. About 118k lines in all.
The MVP needs perhaps 8–12k of it, in Bayān lines.

## 2. Architecture in Bayān

One process, one I/O worker (phase 1), many fibers. Nothing the UI fiber calls can wait on the network, a child or a
large computation: those run in their own fibers and talk to the UI only through channels.

```
               keys (Io.stdin.read parks)                     curl child (Io.start)
  [input fiber] ──Event.key──┐                    ┌──── [provider fiber] reads SSE lines, parses JSON
                             ▼                    │            │ Event.delta / Event.toolCall / Event.done
                      ┌─────────────┐  Command    │            ▼
  [ticker fiber] ───► │  UI fiber   │ ──────────► [agent fiber]  ──spawn──► [tool fibers] bash/pwsh child,
   Event.tick         │ state+render│ ◄────────── loop: request,              read/write/edit, grep
  (resize poll,       └─────────────┘   Event     tools, repeat            (CPU work: scope(workers: .compute))
   spinner)              writes Io.stdout                                  results ──► agent fiber
```

- **UI fiber**: owns the screen model and the only `Io.stdout` writer. It loops on one `Receiver<Event>`; every other
  fiber holds a shared `Sender<Event>` (`sender.share()`, §13.6). Bayān has no `select` (`select` is reserved,
  spec line 130), so a single union-typed event channel is the design, not a workaround. Rendering is diffed and
  coalesced: on a burst of deltas it renders once per tick, not once per delta.
- **Input fiber**: `Io.stdin.read(to:)` parks only that fiber (§13.7; Windows uses a stdin reader thread posting to the
  IOCP, `runtime/bayan-rt.c:9519-9526`). It decodes keys (VT sequences, bracketed paste) and sends `Event.key`.
- **Agent fiber**: the turn loop (send request, consume stream, run tool calls, append results, repeat). It owns the
  session and appends each message to the JSONL file. Cancel is a `CancelSource` attached with `scope(cancel:)`
  (§13.3): Esc in the UI calls `src.cancel()`, which unwinds the provider and tool fibers at their next suspend point;
  dropping a running `Child` kills its process tree (§13.7).
- **Provider fiber**: starts `curl -sN --config -` (request headers and body on stdin, so the API key never appears
  in the process list), reads `data:` lines with `readLine(max:)` and parses each with `Json.parse`
  (`lib/std/json/value.byn:23`). Swapping in `kit.http` later changes only this fiber.
- **Tool fibers**: one `spawn` per tool call inside the agent's scope, so parallel tool calls work. Shell tools use
  `Io.start` with a `scope` deadline for timeouts; file tools are short synchronous calls; diffs, big greps and
  markdown of a huge file go to `scope(workers: .compute)` (§13.9, shipped 0.5.3) so they do not starve the UI.

Illustrative sketch, not compiled. Names such as `Terminal`, `Provider` and `ToolCall` are made up; the language
constructs (`scope`, `spawn`, `Channel<T>.open`, `share()`, `while let`, `CancelSource`, `uses suspend`) are §13's.

```csharp
// ILLUSTRATIVE ONLY: not compiled, API names are placeholders.
union Event {
    key(Key k)
    delta(string text)
    toolStarted(string id, string name)
    toolFinished(string id, string output)
    turnStarted(CancelSource cancel)                       // a fresh source per turn: a canceled one stays canceled
    turnDone
    tick
}

union Command {
    prompt(string text)
    quit
}

void main() uses suspend, alloc, console, process {
    let term = Terminal.enterRaw()                         // extern c layer; restores on drop
    var (events, inbox) = Channel<Event>.open(capacity: 1024)
    var (commands, agentInbox) = Channel<Command>.open(capacity: 8)
    scope {
        spawn readKeys(events.share())                     // parks in Io.stdin.read, never blocks the UI
        spawn ticker(events.share(), every: 33ms)          // coalesced repaint and resize poll
        spawn agentLoop(move agentInbox, events.share())
        ui(move inbox, move commands)                      // the UI runs in main's own fiber
    }
}

void ui(move Receiver<Event> inbox, move Sender<Command> commands) uses suspend, alloc, console {
    var screen = Screen.fresh()
    var CancelSource? turn = null
    while let e = inbox.receive() {                        // the only place the UI waits
        switch e {
            case .turnStarted(c): turn = move c
            case .key(k) when k.isEscape: turn?.cancel()                 // never waits for the agent
            case .key(k) when k.isEnter: try commands.send(.prompt(screen.takeInput()))
            case .key(k): screen.edit(k)
            case .delta(t): screen.appendStreaming(t)                     // no render here
            case .tick: screen.renderIfDirty()                            // one diffed write per tick
            default: screen.apply(e)
        }
    }
}

void agentLoop(move Receiver<Command> inbox, move Sender<Event> events) uses suspend, alloc, process {
    while let cmd = inbox.receive() {
        let cancel = CancelSource()
        try events.send(.turnStarted(cancel.share()))
        scope(cancel: cancel) {                            // Esc unwinds everything below; children are killed
            var calls = Provider.stream(session, sink: ref events)   // curl child, SSE lines, Event.delta
            while !calls.isEmpty {
                scope {
                    for call in calls { spawn runTool(move call, events.share()) }   // parallel tools
                }
                calls = Provider.stream(session, sink: ref events)
            }
        }
        try events.send(.turnDone)
    }
}
```

What this design does not protect against, in phase 1: every fiber shares one worker thread, so a fiber that computes
for a long time without a suspend point, or an `extern c` call that blocks, stalls the UI. The rules are: CPU work over
a few milliseconds goes to `.compute`; no blocking C calls on the I/O worker (the `@blocking` pool is phase 3, R19 in
`docs/specs/027-concurrency/027-spec.md:198`, task T143 unticked); `Fiber.yieldNow()` in long loops. The watchdog
that names a stalling fiber is not built (T251–T258, `CHANGELOG.md:104`); it is planned for 0.5.8 (L6 in
`docs/plans/2026-12-16-057-060-lawh-bayancc-filc-roadmap.md`).

## 3. Component inventory

Effort is engineer-days for the MVP version of the component unless marked "parity".

| Component | Needed for | Bayān today | Borrow from | Effort |
|---|---|---|---|---|
| Fibers, scope, spawn, cancel | everything | **exists** §13.2–§13.5, phase 1 in 0.5.1 | — | 0 |
| Channels (one event bus) | UI decoupling | **exists** §13.6; no `select` (reserved word) | Rein `RenderLoop.cs` (single consumer of an event channel) | 0 |
| CPU offload | diffs, big greps | **exists** `scope(workers: .compute)` 0.5.3 (`docs/bayan-roadmap.md` 0.5.3 row) | — | 0 |
| Child processes, streamed pipes, tree kill | bash/pwsh tool, curl | **exists** §13.7 `Io.start`, `takeStdout`, `readLine(max:)`; `posix_spawn` and `CreateProcess` + Job object in `runtime/bayan-rt.c`; tests `tests/cases/run/child-*` | Rein `WindowsShell.cs:233-306` (args, job, temp .ps1) | 1 |
| HTTPS client | providers | **missing**: no `socket`/`connect`/TLS in `runtime/bayan-rt.c` (0 matches); sockets are a separate, unwritten spec (`CHANGELOG.md:104`); `kit.http`, `kit.tls` are "spec" (`docs/bayan-library-tiers.md:132-134`) | MVP: `curl` child (Q8); later `kit.tls` over a C library | 3 (curl); 30–60 (native `kit.http` + TLS via C lib) |
| SSE parsing | streaming | **missing** (trivial on `readLine`) | Pi `pi-ai/dist/api/*` event shapes | 1 |
| JSON parse and encode | wire format, sessions | **exists** dynamic tree: `lib/std/json/value.byn` (`Json.parse`, `Json.encode`), `reader.byn`; typed `fromJson` derivation is spec-only (v0.2a plan) | — | 2 (typed wrappers by hand) |
| Provider adapters | chat | **missing** | Pi `pi-ai/dist/api/anthropic-messages.js`, `openai-completions.js`, `openai-responses.js`; Rein `AnthropicChatClient.cs` (503 lines, accumulator + retry) | 5 MVP (2 protocols); 40+ parity |
| Agent loop | turns, tool dispatch | **missing**; tool registry via `Owned<dyn Tool>` works today (leak fixed 0.5.6) | Pi `pi-agent-core` (1.4k lines), Rein `Agent.cs` (764) | 4 |
| Tools read/write/ls/find | — | **exists** underneath: `Io.readText`, `Io.writeFile`, `Io.open`/`File.read(at:)`, `Fs.entries`, `std.fs.glob` (`lib/std/fs/glob.byn`) | Pi `core/tools/read.js` (296), `write.js`, `ls.js`, `find.js`, `truncate.js` | 4 |
| grep tool | — | **exists** underneath: `std.regex` linear-time (`lib/std/regex/regex.byn`, 887 lines); or shell out to `rg` | Pi `grep.js` | 2 |
| edit tool + diff | — | **missing** diff | Pi `edit.js` + `edit-diff.js` (706 lines, fuzzy match); Codex `apply-patch` | 5 |
| bash / PowerShell tool | — | **partial**: process side exists; shell resolution and bash-habit bridge missing | Rein `WindowsShell.cs`, `PwshBridge.cs`, `pwsh-prelude.ps1` (1,551 lines, reusable as is) | 5 |
| Sessions (JSONL, resume) | — | **partial**: `Io.create` + `File.write` appends after the previous write (§15.1 "Open files"); no append-to-existing mode | Pi `core/session-manager.js` (1,568) | 3 MVP; 10 parity (tree, branches) |
| Terminal raw mode | TUI | **missing**: no `termios`/`tcsetattr`/`SetConsoleMode` in the runtime (0 matches) | Rein `RawTerminal.cs` (483: termios layouts per OS, Windows console flags) | 3 via `extern c` (0.5.2) + `comptime if` (0.5.5) |
| Terminal size, resize | TUI | **missing** (no `ioctl`, `TIOCGWINSZ`, `GetConsoleScreenBufferInfo`, `SIGWINCH`) | Rein; poll size on the tick fiber instead of a signal | 2 |
| isatty, color detection | TUI, `-p` mode | **missing** as a builtin (`isatty` 0 matches; `src/driver/main.byn:457`, `:697` note Q1117) | — | 1 via `extern c` |
| Key decoding, bracketed paste | editor | **missing** | Rein `KeyDecoder.cs` (282), `KeyReader.cs`; Pi `pi-tui/dist/keys.js`, `stdin-buffer.js` | 3 |
| Display width, graphemes | layout, wrapping | **missing**: `s.graphemes` and `std.text` are "not in 0.5" (spec line 214); only `\w`/`\d` tables (`lib/std/regex/unicode.byn`) | generate East Asian Width + emoji tables like `unicode.byn`; Pi `pi-tui` width logic | 5 |
| Renderer (diffed lines) | TUI | **missing** | Pi `pi-tui/dist/tui.js` (differential line renderer), Rein `Screen.cs`, `Renderer.cs` | 5 MVP; 20 parity |
| Line editor | input | **missing** | Rein `InputBox.cs` (1,332), Pi `editor-component.js`, `kill-ring.js`, `undo-stack.js` | 5 MVP; 15 parity |
| Markdown, syntax color | output | **missing** | Rein `MarkdownLite.cs` (line-buffered streaming markdown); Pi theme | 4 |
| Config, env, API keys | — | **partial**: `Env.get` exists; no keychain | Pi `auth-storage.js`, `settings-manager.js` | 2 |
| Compaction, token counting | long sessions | **missing** | Pi `core/compaction/compaction.js` (751) | 5 (daily driver) |
| Ctrl+C, signals | cancel | **partial**: in raw mode Ctrl+C is a byte, so no signal API is needed; no user signal API in the spec | — | 0 |
| Clipboard, images | parity | **missing** | Pi `utils/clipboard*.js` (shells out to `pbcopy`, `powershell.exe`) | 4 |
| MCP, extensions, OAuth | parity | **missing**; extensions need a plugin story (no dynamic loading) | Pi `pi-mcp`, `extensions/`, `pi-ai/dist/oauth.js` | 40+ |

## 4. Blockers, ranked

| # | Blocker | Impact | Fix and release |
|---|---|---|---|
| 1 | **String reassignment leaks (Q31)** | An interactive loop that rebuilds lines, input buffers and stream text on every key or delta grows without bound; a 100,000-line probe reached 71.5 GB (`docs/specs/033-owned-text/033-spec.md:11-17`). A harness runs for hours | Spec 036 P1 in 0.5.7, spec 033 `Text` in 0.6.0 (L5 in the 057–060 plan). Until then: per-turn and per-frame arenas (`provide alloc`, §7.7), `StrBuf` reuse, few long-lived `string` fields. The MVP can ship with this; the daily driver cannot |
| 2 | **No HTTPS** | No direct provider calls | MVP: a `curl` child (Q8: "curl shell-outs now; `kit.tls` wraps a C library in v0.3", `docs/bayan-library-tiers.md:389,413`). `curl` ships with Windows 10 1803+, macOS and most Linux distributions. Real fix: a sockets spec (not written) + `kit.tls` over a C library (needs the `@blocking` pool or a non-blocking TLS API driven by the event loop) + `kit.http`. No release assigned |
| 3 | **No terminal control** (raw mode, size, isatty, VT enable on Windows) | No TUI at all | Possible today through `extern c` (0.5.2) with `@cLayout` termios per OS under `comptime if` (0.5.5), and `GetConsoleMode`/`SetConsoleMode` from kernel32. The termios layout differs by OS and libc (Rein `RawTerminal.cs:23-60` documents exactly this). Better: runtime builtins `Terminal.enterRaw()`, `Terminal.size()`, `Io.stdout.isTerminal`; Q1117 already asks for the console code page. Not scheduled; a small runtime task |
| 4 | **No `@blocking` pool, no watchdog** (phase 3 R19; T251–T258) | Any blocking C call (a future TLS library, a slow `stat` on a network drive) freezes the UI; nothing reports it | 0.5.8 for watchdog and run-loop bridge (L6); `@blocking` pool has no release. Workaround: wrap blocking C calls in `scope(workers: .compute)` |
| 5 | **No display width or grapheme segmentation** | Wrapping and cursor math break on CJK, emoji, combining marks | Generated tables in a `std.text` or app module; spec lists `graphemes` as `std.text`, after 0.5 (spec line 214). ~1 week of work, can live in the app |
| 6 | **Stored closures (`dyn (A -> B)`)** | Callbacks for key bindings, tool hooks and component events | 0.5.7 (`docs/bayan-lambdas-and-closures.md`, tier 3). Not a hard blocker: `Owned<dyn Interface>` and channels cover it today |
| 7 | **One I/O worker in practice** | The UI shares a thread with stream parsing | Acceptable with coalesced rendering; parsing an SSE line is microseconds. Multi-worker I/O exists in phase 2; module storage across workers is open (`CHANGELOG.md:104`) |
| 8 | **No typed JSON decode** (`@derive(Decode)`, `fromJson`) | Hand-written readers for every wire shape | v0.2a plan item; hand-written readers on `JsonValue` are fine for the MVP |
| 9 | **No file append mode, no file watching** | Session resume rewrites; no live reload of settings | Small std additions |
| 10 | **`Untrusted` at the process sink** | Model-produced commands are outside data; `Io.start` with an `Untrusted` argument is BYN2786 (§13.7) | Not a blocker, a feature: the harness unwraps with `trustUnchecked() because "the user approved this tool call"` at the one place where permission is granted |

## 5. Windows and PowerShell

How Rein does it (C#, `~/Developer/extrode.com/rein`, license ISL-NETC; the design is the owner's own and reusable):

- **Shell choice** (`src/Yoke.Core/WindowsShell.cs:43-120`): `YOKE_SHELL` if set; else Git for Windows `bash.exe` found
  next to a `git.exe` on `PATH` or under `ProgramFiles`/`LocalAppData\Programs`; else busybox-w32; else `pwsh.exe`;
  else `powershell.exe` on `PATH`; else `%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe`. It never
  searches `PATH` for `bash.exe`, because `System32\bash.exe` is the WSL launcher.
- **Tool description per shell** (`WindowsShell.cs:122-145`): the model is told which syntax it is writing (POSIX
  `bash -c`, busybox `sh -c` with no `[[ ]]`, or PowerShell with notes).
- **PowerShell bridge** (`src/Yoke.Core/PwshBridge.cs`, 1,229 lines; spec `docs/specs/016-powershell-bash-parity`):
  a rewriter for bash habits that have one exact PowerShell meaning (`2>/dev/null`, `export X=1`, `&&`/`||` on 5.1,
  quoted heredocs); a hint table for constructs it cannot run (`if/then/fi`, `for/do/done`, `[[ ]]`, `$(( ))`,
  `${VAR:-x}`; `PwshBridge.cs:205-215`); a prelude of Unix-named functions (`grep`, `sed`, `head`, `tail`, `cat`,
  `ls`, `wc`, `find`, ...; `PwshBridge.cs:68-72`, `src/Yoke.Core/pwsh-prelude.ps1`, 1,551 lines); version detection
  from the file version, not by starting the shell (`PwshBridge.cs:30-55`).
- **Invocation** (`WindowsShell.cs:233-306`, `PwshBridge.cs:160-200`): the command goes into a temporary `.ps1` file
  (avoids the 32,767-character command-line cap); `pwsh -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command
  <wrapper>`; the wrapper sets UTF-8 output encoding, dot-sources the prelude, compiles the file into a script block
  (a parse error prints an unlocalized marker), pipes error records to stdout as text, and maps `$?`/`$LASTEXITCODE`
  to a bash-like exit code.
- **Process tree**: each shell is assigned to a Job Object right after start; `KillGroup` ends it
  (`WindowsShell.cs:176-184`, `:307`).
- **Terminal** (`src/Rein/RawTerminal.cs:276-298`): clears `ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT`, sets
  `ENABLE_VIRTUAL_TERMINAL_INPUT | ENABLE_PROCESSED_INPUT`, and restores the original mode on every exit path.
- **Threading** (`src/Rein/KeyReader.cs:8-52`, `RenderLoop.cs:7-33`, `Program.cs:3532-3541`): a dedicated background
  thread reads raw input into a `Channel<InputEvent>`; the agent runs as a background task and writes events into a
  channel; the render loop is "the sole console writer". This is the same shape as section 2, with threads and
  tasks where Bayān uses fibers.

Pi, for comparison: a separate `powershell` tool (`pi-coding-agent/dist/core/tools/powershell.js`, 51 lines) and
`utils/shell.js:179-187` (finds `pwsh.exe`, then `Program Files\PowerShell\7`), with no bash bridge.

What Bayān needs:

| Need | State |
|---|---|
| Start `pwsh.exe`/`bash.exe` with arguments, no shell re-parse, `.bat`/`.cmd` refused | **exists** (`Io.start`, §13.7, §15.1) |
| Job Object tree kill on drop | **exists** (§13.7 "Dropping a running `Child`") |
| Non-blocking pipes on Windows | **exists** (IOCP, `runtime/bayan-rt.c:9574`, `:9688`) |
| `PATH` search for a given file, `ProgramFiles`, `SystemRoot` | **exists**: `Env.get`, `Fs.fileExists` |
| Console raw mode + VT output/input flags | **missing**: `extern c` to kernel32 `GetStdHandle`, `GetConsoleMode`, `SetConsoleMode` (scalars only, works with 0.5.2 FFI) |
| Console code page / UTF-8 output | **missing** (Q1117, `src/driver/main.byn:697`); call `SetConsoleOutputCP(65001)` through `extern c` |
| Console size | **missing**: `GetConsoleScreenBufferInfo` with a `@cLayout` struct |
| Port of the bridge | Rewriter and hints: ~3 days in Bayān (`std.regex` exists); the prelude `.ps1` is copied verbatim |

## 6. Port or write

| Harness | Language | Size (approx.) | Distance to Bayān | Fit |
|---|---|---|---|---|
| **Pi** | TypeScript (Node) | ~118k lines JS measured above; clean layering: `pi-ai` → `pi-agent-core` → `pi-coding-agent`, with its own `pi-tui` (no framework) | Far in memory model (GC object graphs, closures everywhere, `any`-typed JSON); near in structure (async/await becomes plain calls on fibers) | **Best blueprint**: smallest core, owner already uses it, MIT, its TUI is self-written so the design ports, not a dependency |
| **Codex CLI** | Rust (`codex-rs`) | Several hundred k lines (not measured here) incl. sandboxing, MCP, app server | Near in memory model (ownership, enums, `Result`); tokio `async` maps to colorless fibers by deleting `.await` | Good source for specific pieces: `apply-patch`, exec with process groups and sandbox policy, SSE handling. Too big and too dependent on crates (ratatui, reqwest, rustls, serde) to convert whole |
| **Goose** | Rust | Large (not measured); MCP-first | Same as Codex | MCP client design only |
| **OpenCode** | TypeScript (Bun) + TUI framework | Large (not measured) | Like Pi, plus a client/server split | Less useful than Pi |
| **Aider** | Python | Large (not measured) | Far (dynamic, GC, litellm) | Edit formats and repo map ideas only |
| **Rein** | C# | 86k lines in `src/Rein`, `Yoke.Core`, `Yoke.Host` | Closest syntax (Bayān is C#-like), but class-based and GC'd | **Windows shell, PowerShell bridge, raw terminal, key decoding, streaming markdown**: proven on the owner's machines |

What "conversion" realistically means: no harness converts mechanically, because the cost is not the syntax but the
runtime under it. A TypeScript or Rust harness leans on its ecosystem (Node `child_process`, `fetch`, `undici`;
tokio, reqwest, rustls, ratatui, serde) and on a GC or a borrow checker that Bayān does not share. Converting means:
keep the architecture, the wire formats, the tool contracts and the test cases; rewrite each module by hand (or by
agent, module by module, with the original's behavior as the oracle) in idiomatic Bayān, with structs instead of
object graphs, `union` instead of tagged objects, `fails` instead of exceptions, fibers instead of promises.
Rust → Bayān is closer per line (ownership and enums carry over) but Codex is several times Pi's size and its
pieces are entangled with crates. TS → Bayān needs more redesign per line but there are far fewer lines, and Pi's
modules are small and separable. Expect ~1 Bayān line per JS line for logic, less for UI glue.

**Choice**: use Pi as the blueprint and the behavior oracle (tool schemas, prompts, session format, provider event
mapping, TUI renderer design), Rein for the Windows and terminal parts, and Codex for `apply-patch` and exec policy.
Keep Pi's session JSONL format so sessions open in both tools, which also gives a free differential test.

## 7. Recommendation and staged plan

Build it, as **"Pi's design, rewritten in Bayān"**, starting now with the curl transport and an `extern c` terminal
layer. Do not wait for `kit.tls` or `Text`; keep both behind narrow interfaces (`Transport`, `Terminal`) so they are
swapped, not rewritten. Treat the project as Bayān's dogfood app for interactive programs: every blocker found becomes
a Bayān issue, as Sūq and Lawh do now. Ask Bayān for three small runtime items, which help every CLI: `Terminal`
raw mode and size, `Io.stdout.isTerminal`, and a file append mode.

| Stage | Weeks | Scope | Exit check |
|---|---|---|---|
| 0. Spike | 1 | Raw mode + key echo, `curl` SSE stream printed by fibers while typing stays responsive, on macOS, Linux, Windows | Typing latency stays under 16 ms while a stream and a `bash` child run (manual + a scripted pty test) |
| 1. Headless core | 2–3 | Anthropic + OpenAI-compatible adapters, agent loop, tools read/write/edit/ls/grep/find/bash, JSONL sessions, `-p` print mode | Golden runs against a fake provider (a local script that replays recorded SSE); Pi's tool tests ported as cases |
| 2. Windows shell | 1 | Shell resolution, temp `.ps1` wrapper, prelude, rewriter, hints (Rein port) | Rein's `PwshBridge` test vectors pass on Windows CI |
| 3. TUI MVP | 2–3 | Event bus, diffed inline renderer, line editor, streaming markdown-lite, Esc cancel, status line, width tables | MVP done (6–9 weeks total); 4-hour soak with LeakSanitizer and RSS ceiling, given Q31 |
| 4. Daily driver | 8–12 | Compaction, permissions, model registry, retries/backoff, settings, AGENTS.md, multi-line editor, images, resize | Owner uses it for a week instead of Pi |
| 5. Parity | 16–30 | OAuth, more providers, session tree, MCP, RPC/JSON modes, themes, export; native `kit.http` once sockets and `kit.tls` land | Feature checklist against Pi's `README.md` |

Risks to watch: Q31 leaks before 0.6.0 (mitigate with arenas, measure in the stage 3 soak); a blocking call on the I/O
worker freezing the UI before the 0.5.8 watchdog (rule: every `extern c` call is reviewed, slow ones go to
`.compute`); `curl` availability and version differences (pin to `--config -` and `-N`, check `curl --version` at
start, ship a fallback message); compiler bugs in a program larger and more interactive than any Bayān program so far.

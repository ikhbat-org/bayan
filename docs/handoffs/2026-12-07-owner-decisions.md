# Owner decisions and actions, 2026-12-07 (unattended session)

Each item says what was done meanwhile (the conservative option) and what you pick. Nothing here blocks the work in
flight.

## Start these ccc chats

| Branch | Handoff | Covers |
|---|---|---|
| `feat/027-w3b-stdin-child-ccc` (pushed, base a27970d19e = w3a's `T98 DONE`) | `docs/handoffs/2026-12-07-ccc-027-w3b.md` | T106–T119, T121–T122, T125 (stdin readLine, POSIX child streaming and lifetime, abort cases) |
| `feat/027-shield-ccc` (pushed, e8e8b0b7c3), if not started yet | `docs/handoffs/2026-12-07-ccc-027-shield.md` | T76 rest, T77, T78, T158 with your Q1 (a), Q4 (a) |

## Questions from ccc w3a (`feat/027-w3a-io-impls-ccc`, T93–T95, T98–T102)

The branch implemented the option named first in each item. Its handoff
(`docs/handoffs/2026-12-07-ccc-027-w3a-io-impls.md`, *Questions*) has the full text.

- **W3A-1** Deadlock panic names the spawned function and the spawn's location (`main`: its declaration; a test: its
  title line). Other pick: the location of the wait itself, which means every suspending runtime call takes a location.
- **W3A-2** Operation words in the panic: `receive`, `send`, `join`, `limit:`, `scope`, `Io.stdin`. The spec names only
  `receive`. Pick: keep these words, or give other wording.
- **W3A-3** Under `Io.Blocking`, a `spawn` whose inline child failed or was canceled returns normally; the parent sees
  the cancel at its next suspend point. Other pick: make the `spawn` itself a cancel point under Blocking.
- **W3A-4** Decision 7's refusals under `Io.Simulated` are not implemented (`Io.start` is T120, and stdin
  `read(max:)`/`readLine(max:)` have no task yet). Meanwhile a fiber parked on the OS under Simulated makes the scheduler
  wait on the OS. Pick: add a task for the stdin refusals, or fold them into w3b's T120.
- **W3A-5** Test blocks run under `Io.Simulated` only in programs that run fibers, so `Uptime.now()` in a test of a
  fiber-free program reads the real clock. Pick: accept, or require Simulated time in every test block.
- **W3A-6** `run/simulated-all-parked.test` also carries an `.exitcode` (3), beyond T100's listed files. Pick: accept.
- **W3A-7** `Io` values get a C type (`int32_t`), which changes one row of
  `emit-c/SelfhostEmitterT2Tests/Synth_MatchesCSharp` from the C# reference. Other pick: lower `Io` values only inside
  `provide io:`, leaving `let x = Io.Blocking` without valid C.
- **W3A-8** The Simulated deadlock panic is raised on the scheduler, not the stuck fiber, so that fiber's
  `defer panicking` handlers do not run (the process aborts either way). Under Blocking it is raised on the stuck fiber.
  Pick: accept the difference, or raise on the stuck fiber in both.
- **W3A-9** `Io.Evented` still ends its loop silently when every fiber is parked with nothing to wake one. Pick: keep, or
  make Evented panic like Simulated does.

## Laws branch (`feat/027-laws-enact`, proofs for L059, L060, L062, L063)

- **L060's *Counterexample looks like* does not compile** as written. That section is your text, so the agent did not
  edit it. Pick: rewrite it yourself, or let an agent propose wording for you to approve.

## w1d (T105, Windows stdin reader thread)

- The fix "cancel the reader's pending `ReadFile` before spawning a child with piped stdin" is not caught by its test on
  wlt1: with that line removed (`test/027-w1d-break-f`, 75eacd5929) the runtime part still passes. The hang the
  handoff predicts does not happen on wlt1's Windows build. Done meanwhile: the line stays (harmless, guards older
  Windows builds); a LOW in `work/todo.md`. Pick: keep the line, or drop it and its test part (f).

## Done without you (for the record)

- w2b's expected file `cli/SelfhostDefaultT1Tests/ExplainsEveryDocumentedCode-297` was stale after fix 6285519cdf
  (function values moved from BYN3217 to BYN3221); regenerated from the compiler at the w2b merge.
- The VM's 4-job suite kills `sem/SelfhostSemanticsT17Tests` builds for memory (exit 137, 8 GB VM); these classes are
  rerun at 1 job before a merge.

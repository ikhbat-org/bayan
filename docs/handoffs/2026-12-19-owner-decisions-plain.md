# Open owner decisions, in plain language (12-19, 10:30)

Status: open (owner)
Release: 0.5.8
Sources: docs/bayan-questions.md (Q1398, Q1404, Q1405, Q1408–Q1410), docs/design/2026-12-19-plain-function-params-escape.md, docs/design/2026-12-19-process-cleanup-and-signals.md, docs/design/2026-12-19-per-module-c-cache.md, Neon (neon-think2, 10:25; Q1410 and plain params earlier)

Each entry: what it is, an example, what is in force now, Neon's take, mine. "In force" means it is built that way
today, so doing nothing is safe.

## 1. Plain function parameters: may a function keep one? (A or B)

A plain function parameter is borrowed for the call; a lambda passed to it may point at the caller's locals.

```bayan
void keep(by (() -> void) g, to out (() -> void) h) { h = g }   // stores the borrowed lambda
for i in 0..2 { let n = $"{i}"; keep(by: () => print(n), to: out h) }
h()   // would print a dead `n`
```

- **A (in force):** `keep` compiles; the *call* is refused when a capturing lambda would escape (BYN3002).
- **B:** `keep` itself is refused: plain means "only for the call"; to keep a function, take `dyn`.
- **Neon:** A now (it is sound), switch to B if Lawh's real `Ui` code is refused under A.
- **Mine:** B: the error lands where the mistake is, it matches the spec's own sentence, nothing in our code breaks.

## 2. Q1404: where cleanup runs when the program is killed (Ctrl-C, SIGTERM)

`Process.cleanup { restoreTerminal() }` must run even when the program dies from a signal.

- **In force:** inside the signal handler. The body may only do signal-safe things (write bytes, reset the
  terminal), no allocation, no waiting. Exit code stays 128+signal.
- **Alternative:** a helper thread receives the signal and runs the cleanup; the body could do more, but the main
  program keeps running while it does.
- **Neon:** keep in force. **Mine:** same.

## 3. Q1405: a program that listens for Ctrl-C while it runs a child process

```bayan
let sig = Signals.receive([.interrupt])   // the app wants Ctrl-C itself (e.g. cancel, not quit)
let child = Process.start("make")
```

- **In force:** Ctrl-C goes to the app only. The child is not signalled; the app decides (dropping `child` kills it).
- **Alternative:** the child gets Ctrl-C too, and the app is told.
- **Neon:** keep in force (a REPL or editor wants Ctrl-C to cancel, not kill the build). **Mine:** same.

## 4. Q1398: what `Time` means

Today `Time.now()` is a moment (nanoseconds since 1970). The spec's §16.5 uses `Time` for a time of day (14:30)
next to `Date` and `DateTime`.

- **(a)** rename the built-in to `Instant` (`Instant.now()`), keep `Time` as a deprecated alias until 0.6, and use
  `Time` for time of day.
- **(b)** keep `Time` as the moment and call time of day `TimeOfDay`.
- **Neon:** (a). **Mine:** (a); it is what Swift/Rust/Java call it, and the spec already says `Instant`.

## 5. Q1408: flags `bayan cc` adds when you don't pass `--mode`

`bayan cc -c glue.c` compiles your C glue for a Bayān program.

- **In force:** only the target flags (for example `-target aarch64-linux-gnu`). Your warnings stay on.
- **(a)** act like `--mode debug` (`-O0 -g ...`).
- **(b)** always add the C dialect flags Bayān's own C uses (`-std=c11 -fwrapv -ffp-contract=off`), and the
  optimization flags only with `--mode`.
- **Neon:** (b): same dialect as `bayan build`, so headers and ABI agree; optimization stays yours.
  **Mine:** (b), but without `-w`, so your warnings stay visible.

## 6. Q1409: may `bayan cc` take `.byn` files?

- **In force:** no; `bayan cc` is for C and Objective-C. `.byn` goes through `bayan build`.
- **Alternative:** `bayan cc main.byn glue.c` compiles both.
- **Neon:** keep in force. **Mine:** same; revisit in `bayan cc` phase B.

## 7. Q1410: the per-module C cache (`--split-c`)

Splitting the compiler's C into one file per module made a one-module rebuild 77 s → 13 s (landing now).

- Choices: one C file per module (vs per source file); shared helpers in one `prog-helpers.c`; opt-in only
  (`--split-c` or `BAYAN_SPLIT_C`), in every mode; objects get their own 20,000-entry cap.
- **Neon:** all of the above. **Mine:** same; make it the default for `debug` builds once the runtime-speed check
  of a split-built compiler is done.

## 8. glibc 2.28: which Linux machines can run our release binary

Our Linux binaries are built on Ubuntu 24.04, so they need glibc 2.39 or newer. Debian 11/12, Ubuntu 20.04/22.04
and RHEL 8/9 then fail with `version 'GLIBC_2.39' not found`. Building with zig for `x86_64-linux-gnu.2.28` makes
one binary that runs on all of them.

- **Neon:** go for 0.5.8, with a release check that lists the binary's glibc symbol versions. **Mine:** go.

## 9. Fil-C compiler binary

Fil-C is a memory-safe C compiler. Every release is already checked with it (the `filc` job). The question is
whether to also *ship* a compiler built with it (safer, several times slower).

- **Neon:** later: Fil-C has no fiber support yet (6 cases are skipped) and is Linux x86-64 only.
  **Mine:** later, when fibers work under Fil-C.

## 10. BYN2780 (an `Arena` passed by plain parameter)

Settled; nothing to decide. Copying an `Arena` is refused at compile time (BYN2780, "use `move` or `ref`"); the
crash Lawh saw came from old fixtures. Removed from the list.

## Answering

A line per number is enough, for example "1 B, 2–7 as recommended, 8 go, 9 later".

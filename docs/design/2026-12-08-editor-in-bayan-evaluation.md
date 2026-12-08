# A Zed-like editor in assembly + Bayān: evaluation

Snapshot: 2026-12-08; not maintained. Input to the owner's decision on whether and when to start the editor.

Date: 2026-12-08. Asked by the owner: what would it take to write a stripped-down Zed (similar to zed-mini) in
assembly plus Bayān, with code editing, optional git and full BiDi (Arabic, Hebrew), and how ready is Bayān for real
work? Sources: shallow clones in `~/Developer/remote/{zed,zed-mini,rhun}` and the `feat/027-effects` checkout
(eb2d7bbf71), each read by one research worker. Their full reports, with file:line evidence, are in
`docs/design/assets/2026-12-08-editor-eval/`. All sizes are `wc -l` on tracked files; no program was run or timed.

## Verdict

- **Not now, but a headless start is possible now.** Bayān cannot call C today (`extern`/`unsafe` are spec-only,
  `docs/STATUS.md:120-121`). Without that it cannot open a window, talk to the GPU, load a font, shape Arabic, or link
  tree-sitter. Everything visible on screen waits for FFI.
- **The parts that need no C can start today and are worth doing**: BiDi (UAX #9), grapheme clusters (UAX #29),
  character width, a rope/sum tree, the buffer with undo, multi-cursor editing, and an LSP client over 027's streamed
  child processes. All are pure logic, all are testable headless, and `std.text`/`graphemes` is already on the Bayān
  roadmap.
- **Assembly should be a handful of measured kernels, not the bulk of the code.** rhun proves a whole editor in asm
  is possible (518,792 lines), but it targets x86-64 and reaches arm64 through a 2,386-line translator. Bayān
  compiles to C at about C speed (hash 1.05x, parse 0.75x of C). Asm pays off for rope chunk counting, UTF-8 scans,
  search and pixel blits, and only after a profile says so.
- **BiDi would be the differentiator.** None of the three editors handles it correctly. Zed and zed-mini shape Arabic
  through the platform, but caret placement, click hit-testing and selections assume left-to-right order. rhun draws
  Arabic as isolated letters, left to right. An editor that gets Arabic right would fill a real gap.

## What each repository shows

| | Zed | zed-mini | rhun |
|---|---|---|---|
| Language | Rust, 1.9M lines in 257 crates | Rust, 140,836 lines linked (fork of Zed 0.80, 2023) | hand-written x86-64 asm, 518,792 lines |
| Platforms | macOS, Linux, Windows, web, iOS | macOS Apple Silicon only | Linux x86-64, macOS arm64 (translated), Windows x64 |
| Dependencies | tree-sitter, wgpu/Metal/D3D11, CoreText/DirectWrite/cosmic-text, etagere | tree-sitter, Metal, CoreText, font-kit | none (own TrueType rasterizer, own X11/Wayland wire clients, no libc on Linux) |
| Text structure | sum tree (3.5k) + rope (4.4k, 128-byte chunks with u128 bitmaps) + CRDT buffer (6.7k) | same design, older: sum tree 2.1k, rope 1.7k | gap buffer + line index, undo with grouping (3.4k) |
| Rendering | GPU, instanced batches, glyph atlas, line-layout cache across frames | Metal, one pass per primitive type, 4x4 subpixel glyph atlas | software canvas, 3 rotating IOSurfaces on macOS, wl_shm damage on Wayland |
| Syntax | tree-sitter, incremental, background reparse | tree-sitter | own per-line grammars (1.8k + 1.5k grammar files) |
| LSP | in-core client (2.9k + glue in `project`) | in-core client (0.9k + 1.2k glue) | none in core; an external extension process translates |
| Shaping | yes, via the platform | yes, via CoreText | none (no GSUB/GPOS) |
| BiDi caret, hit-test, selection | logical only; RTL hit-testing wrong; a code comment says UAX #9 support is incomplete | logical only; wrap measures each character alone, so Arabic widths are wrong | none |
| Hand-written asm / SIMD | none | none | all of it; about 16 SSE2 lines in total |
| Essential core, as it exists | 60–90k lines of Rust, one platform | about 79k lines of Rust; 25–40k estimated for a single-buffer rewrite | 45–55k lines of asm |

What to copy:

- **From Zed:** the sum tree as the one index for rope, folds, wraps and selections (O(log n) coordinate conversion
  between layers). Rope chunks with bitmaps, where offset/line/UTF-16 conversion is popcount and shifts. This is the
  best asm target in the whole design. The layered display map that passes only edits upward. A line-layout cache kept
  across two frames. Incremental tree-sitter with a 1 ms synchronous budget.
- **From zed-mini:** proof that the useful core is about 4% of Zed, and a list of what can be dropped: multi-buffer,
  CRDT (replace with a plain undo log), Copilot, block decorations, RPC, most of the workspace UI.
- **From rhun:** draw only when something changed. Software rendering presented through IOSurface/wl_shm/DIB, with no
  GPU code at all. A static binary with grammars parsed on first use. Extension and language work in separate
  processes, metered to stay inside the frame budget. It also shows what not to copy for BiDi: a monospace cell grid,
  one glyph per code point, and a glyph cache keyed by code point.

## What BiDi support actually requires

No editor here can be ported for this. Bayān would design it:

1. **Shaping:** HarfBuzz through C, or the platform shaper (CoreText, DirectWrite). Writing an OpenType GSUB/GPOS
   engine in Bayān is possible but is a large project on its own.
2. **UAX #9 (BiDi algorithm):** paragraph levels, run reordering, mirroring, and isolates for code (an Arabic string
   literal inside an LTR line). A pure-logic library, a good fit for Bayān's `std.text`.
3. **UAX #29 grapheme clusters:** so the caret steps over a letter plus its harakat as one unit.
4. **A visual cursor model:** a logical-to-visual map per line, caret affinity at run boundaries, a choice between
   visual and logical arrow-key movement (both have users), and selections painted as several visual segments.
5. **A glyph cache keyed by font, glyph id and size**, not by code point, and line layout per shaped run.

Items 2–4 need no C and can be built and tested now.

## How ready is Bayān for real-world code

**Ready for command-line tools and compilers; not ready for GUI programs.** The compiler is about 125k lines of Bayān
and runs at close to C speed. Weekly releases since 0.1.0 (2026-11-02). Ranked prerequisites for an editor:

| # | Needed | State | Where it is planned |
|---|---|---|---|
| 1 | C FFI: `extern c`, `@link`, pointers, `unsafe` | missing | spec 023 #17, phase 4; tasks not written |
| 2 | C calling back into Bayān; storing function values | missing | §18; closures cannot be stored or returned (§3.16) |
| 3 | `@cLayout` / `@packed` structs (OS structs, vertex buffers) | missing | §18, plan v0.2a |
| 4 | Shaping and BiDi | missing | needs #1 for HarfBuzz; UAX #9 can be pure Bayān |
| 5 | Graphemes, normalization, character width | missing | `std.text` on the roadmap |
| 6 | Rope, generic containers with methods | partial | no generic methods on types yet (§11) |
| 7 | Streamed child process I/O (LSP client) | branch | 027 phase 1, in 0.5.0 |
| 8 | Fibers, channels, cancellation | branch | 027 phase 1, in 0.5.0 |
| 9 | OS threads (parse and highlight off the UI thread) | missing | 027 phase 2, after 0.5.0 |
| 10 | File watching | missing | needs #1 |
| 11 | Linking `.s` files or inline asm | missing | spec Appendix B, deferred; sabk is internal |
| 12 | Fast edit-compile loop | slow | compiler self-build 32.6 s, one-file rebuild 30.3 s (target <100 ms) |
| 13 | Debugger | partial | `#line` + `-g`: lldb steps through the generated C |
| 14 | Packages and lockfile (tree-sitter grammars, bindings) | missing | spec-only |
| 15 | Files, JSON, regex, time | present | `lib/std`, `Io`/`Fs` builtins |

Present 1, partial/branch 5, slow 1, missing 8. Items 1–3 are the real gate: until they land, the editor would have to
be C with Bayān unable even to be called from it, because Bayān cannot export to C or import from it.

## My take

**Do it, but in two phases, and keep assembly small.**

- **Phase 0, can start after 0.5.0 (027 phase 1 merged):** a headless editor core in Bayān, plus `std.text`.
  - UAX #9 and UAX #29 checked against Unicode's own conformance files (`BidiCharacterTest.txt`,
    `GraphemeBreakTest.txt`).
  - Sum tree and rope.
  - Buffer, undo log and multi-cursor editing.
  - Display map (wrap, fold, tab).
  - The visual cursor model, tested on synthetic glyph advances.
  - An LSP client over 027 child processes.
  - Driven by a golden test suite like the compiler's. The roadmap already wants `std.text`.
  - Starting with 0.5.0 instead of today avoids building on fibers that are still on a branch.
- **Phase 1, after spec 023 phase 4 (FFI with callbacks and `@cLayout`):** one platform shell, macOS arm64 first.
  - HarfBuzz + FreeType (or CoreText) for glyphs.
  - Software rendering presented through IOSurface, as rhun does, before any GPU code. It is simpler, needs no
    shaders, and rhun shows it is fast enough for an editor.
  - tree-sitter linked as C.
  - Then Linux (Wayland), then Windows.
- **Phase 2, after 027 phase 2 (threads) and asm linking:** parse and highlight on worker threads. Hand-written
  asm for the profiled kernels only: rope bitmap counting, UTF-8 validation and line counting, search, blits. Git
  as optional, on libgit2 or the `git` CLI.

Rough size: 25–40k lines of Bayān for the core (zed-mini's estimate, before BiDi), plus 5–10k for BiDi and text,
plus 5–8k per platform shell, plus a few hundred to a few thousand lines of asm. This is an estimate from the
other editors' sizes, not a plan.

**Why this order:**

- Phase 0 produces things Bayān needs anyway (`std.text`, rope, an LSP client).
- It gives Bayān its first large interactive program. That will surface the language gaps the compiler cannot (stored
  closures, generic methods, long-running memory behaviour).
- It costs nothing in throwaway work if the editor stops there.

**Risks, stated plainly:**

- It competes for the same hours as 027 phase 2, 023 and sabk. FFI is the shared blocker, so the editor wants 023
  phase 4 moved up the roadmap. That is a real priority call.
- Bayān still changes between releases; a 40k-line program pays for every breaking change.
- An asm-first plan would be the costliest choice: two architectures, three operating systems, and no compiler help.
  rhun needed a translator to stay single-source.
- Zed is a moving target with a large team. The case for this editor is size, speed and Arabic, not feature parity;
  scope creep toward Zed's feature list would sink it.

## When to start, in one line each

- **Now:** nothing that needs a window. Optionally write the `std.text` spec (UAX #9/#29, width), which the editor
  and Bayān both need.
- **After 0.5.0:** Phase 0, the headless core and `std.text`.
- **After spec 023 phase 4 (FFI, callbacks, `@cLayout`):** Phase 1, the macOS shell with HarfBuzz and software
  rendering.
- **After 027 phase 2 (threads) and asm linking (Appendix B item or sabk in the driver):** Phase 2, background parsing
  and asm kernels.

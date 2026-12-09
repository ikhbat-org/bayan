# kit.ui: what a rhun-fast, File Pilot-small UI library would take

Snapshot: 2026-12-09; not maintained. Asked by the owner: what would a cross-platform UI library with rhun's speed and
the lowest possible memory take, File Pilot being the size and polish bar? Inputs:
`docs/design/2026-12-09-kit-ui-decisions-so-far.md` (the decisions), `docs/design/2026-12-08-editor-in-bayan-evaluation.md`
and its rhun report, `docs/STATUS.md`. Line counts are estimates from other projects' sizes unless marked measured.

## Verdict

- **Feasible, and the decisions so far are sound. The schedule is the problem, not the design.** The decided list is a
  full UI framework (markup, CSS compiler, layout, 20 controls, text input, accessibility, three OSes). A realistic
  Windows-only first version is 60–100k lines of Bayān; each further OS adds 15–25k.
- **Nothing can draw until Bayān calls C.** `extern` and `unsafe` are spec-only (`docs/STATUS.md:120-121`), and callbacks
  plus `@cLayout` structs are missing too. This is the same gate as Midad's window, spec 023 phase 4, and no tasks are
  written for it yet.
- **Build it under a real app, not ahead of one.** Loom stalled as a framework without an app. Midad (the editor,
  `~/Developer/ikhbat.org/midad`) needs the bottom half of kit.ui anyway: platform layer, renderer, glyph cache, shaping,
  BiDi, a text cursor. Build those for Midad, inside kit.ui, and grow controls, markup and CSS once a second screen needs
  them. `docs/bayan-views.md` already says "build one `kit.ui` screen before freezing details".
- **Move text input from last to first.** The decided build order puts it at step 6; that is where Loom died. Midad's
  phase 0 builds the hard part (BiDi, graphemes, visual caret, selection) headless, before any window exists. IME
  remains per-OS work, but the core is done and tested by then.

## What the size bar means

Measured 2026-12-09 on macOS arm64 with bayan 0.4.4:

| Binary | Size |
|---|---|
| Bayān hello world | 55 KB |
| Bayān compiler (about 125k lines of Bayān) | 4.16 MB |
| File Pilot 0.8.5, Windows (from its site) | 2.46 MB |
| rhun font asset alone (Iosevka subset) | 263 KB |

The compiler works out to roughly 33 bytes of binary per line of Bayān. At that rate 60k lines of UI code is about
2 MB, before HarfBuzz. **Landing near File Pilot needs:** system fonts instead of bundled ones, a shaper linked in
(HarfBuzz statically linked is the largest single dependency; measure it before deciding), dead-code removal across
the C output (`-ffunction-sections`, `--gc-sections`, `-Os` on cold code), and no embedded CSS parser at run time,
which the build-time style compiler already gives. 2–3 MB is a reasonable target; under 2 MB means no HarfBuzz or a
cut-down build of it.

## What the memory bar means

Pixels dominate everything else:

| Surface | Bytes |
|---|---|
| 1920×1080 at 4 bytes | 8.3 MB per buffer |
| 3840×2160 (4K, or 1080p at 200%) | 33 MB per buffer |
| Three rotating buffers at 4K (rhun's macOS scheme) | 100 MB |
| Glyph atlas 1024×1024, 8-bit coverage | 1 MB |
| Node table for 1,000 visible nodes at 128 bytes each | 128 KB |

So the lowest-memory design is decided by how frames reach the screen, not by the widget tree:

- **Software rendering (rhun)** is the simplest and the easiest to test (pixel-exact golden images), but at 4K it holds
  33–100 MB of CPU-side buffers, and a full-frame redraw writes 2 GB/s at 60 fps. It is fine when only damaged
  rectangles are redrawn, and poor for smooth scrolling of large views.
- **GPU composition (D3D11 / Metal)** keeps the frame in video memory the compositor already owns. The process
  holds command lists and the glyph atlas, a few MB. This is the path to the lowest process memory and to smooth
  scrolling at 4K.
- **Recommended:** one renderer that emits a list of quads and glyphs (the decided "batched quads, glyph atlas"), with
  two back ends. Software first, because it needs no shaders and gives exact golden images. Then a GPU back end per
  OS (D3D11 on Windows, Metal on macOS; Vulkan or GL on Linux later). The app code does not change between them.
- **Budget to hold ourselves to:** an idle window at 1080p, measured as private working set, under 20 MB with the GPU
  back end. Measure File Pilot's idle working set on wlt1 as the comparison before committing to a number.

## Speed: where rhun's speed comes from, and what carries over

rhun is fast because it does little, not because it is assembly: it redraws only when a dirty flag is set, keeps the
event loop on a handful of file descriptors and timers, and caches glyphs. All of that carries over to Bayān, which
compiles to C at about C speed (hash 1.05x, parse 0.75x of C, per the 2026-12-08 evaluation). Rules that keep kit.ui
in that class:

- Zero work when idle: no timers unless an animation or caret blink is running.
- Layout and style recomputed only for dirty subtrees; style resolved at build time, as decided.
- Virtualized lists, tables and trees from day one; nothing proportional to row count except the data.
- A per-frame arena for layout scratch, freed in one step.
- Text shaped once per run and cached across frames (Zed's two-frame line-layout cache).

## The pieces, sized

| Piece | Rough size (Bayān lines) | Difficulty | Shared with Midad |
|---|---|---|---|
| Bayān prerequisites: `extern c`, callbacks, `@cLayout` (spec 023 phase 4) | compiler work | hard | yes, the gate |
| Markup feature in the compiler (`markup`, `@element`, lowering) | compiler work + spec | medium | no |
| Platform layer, Windows (window, input, DPI, vsync, clipboard, cursors) | 4–6k | medium | yes |
| Platform layer, macOS (AppKit through `objc_msgSend`) | 4–6k | medium-hard | yes |
| Platform layer, Linux (Wayland, X11) | 6–10k | hard | yes |
| Renderer: quad batches, glyph atlas, damage, software back end | 3–6k | medium | yes |
| GPU back end per OS | 2–4k each | medium | yes |
| Text: UAX #9, UAX #29, width | 5–10k | hard | yes (Midad phase 0) |
| Shaping binding (HarfBuzz) + font loading | 1–3k | medium | yes |
| Layout: flex + grid subset, measure/arrange | 5–8k | hard | partly |
| Style compiler: CSS subset parser, selectors, cascade at build time | 8–15k | hard | no |
| Event routing, focus, hit testing | 2–4k | medium | yes |
| Controls (the 20 defaults) incl. virtualized list/table/tree | 10–15k | medium | partly |
| Text input: selection, BiDi caret, IME per OS | 4–8k + 1–2k per OS | very hard | yes |
| Accessibility tree: UIA, NSAccessibility, AT-SPI | 4–8k per OS | very hard | yes |
| Golden-image test harness | 1–2k | easy | yes |

Accessibility deserves a line of its own: an own-drawn UI is invisible to screen readers unless it implements each
OS's accessibility API. It is late in the order but must be in the node-table design from the start (stable node ids,
roles, names), or it becomes a rewrite.

## Order that avoids Loom's failure

| Step | Gate | Delivers |
|---|---|---|
| 0 | Bayān 0.5.0 | Midad phase 0: text layer, buffer, visual cursor model, headless and tested |
| 1 | spec 023 phase 4 (FFI) | kit.ui bottom half on Windows: window, input, software renderer, shaping, glyph cache. First app: Midad's window |
| 2 | step 1 | Text input with IME on Windows, scroll, focus; Midad is usable for real editing |
| 3 | markup feature (v0.2 plan) | Node table from markup, layout, the first controls; a second app (a small file browser, the decided `files/` example) as the test bed |
| 4 | step 3 | Style compiler (CSS subset), theming, the rest of the controls |
| 5 | step 4 | GPU back end, accessibility on Windows, memory budget measured against File Pilot |
| 6 | 027 phase 2 (threads) | macOS, then Linux; background shaping and parsing |

## Decisions this needs from the owner

1. **Retained or immediate core.** Still open. The hybrid (static node table from markup, immediate re-evaluation of
   dirty dynamic regions) fits every decision above; the memory and speed numbers here do not depend on the choice.
2. **Midad first as kit.ui's first app**, with kit.ui's bottom half built inside it (recommended), or kit.ui built
   standalone first.
3. **Priority of spec 023 phase 4 (FFI)** on the Bayān roadmap, since both projects wait on it.
4. **Software-only for v1, or software plus a GPU back end** before calling the memory goal met.

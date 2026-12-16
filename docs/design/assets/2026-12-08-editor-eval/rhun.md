<!-- Research worker report, 2026-12-08, read-only audit. Raw; not edited. -->


Summary:
1. rhun is a complete IDE-class editor in hand-written x86-64 assembly: 518,792 lines in 384 `src` files, no libc and no third-party libraries. macOS arm64 is produced by a 2,386-line x86-to-AArch64 translator script.
2. Its core is small. The gap-buffer document with undo is 3.4k lines, editing and multi-cursor 14.7k, and a home-made TrueType rasterizer plus software canvas 6k. About 70% of the code is agents, extensions, git, debugger and similar features.
3. Bidirectional text is absent. There is no shaping, BiDi reordering or visual cursor movement, so Arabic draws as isolated letters left to right.
4. Worth copying: whole-frame software rendering with damage tracking and surface rotation, glyph caching, the dirty-flag event loop, one-grammar-per-language highlighting, and running the LSP client as a separate process.
5. A minimal core as it exists here is about 45–55k lines of asm. It is the strongest evidence that an asm editor is feasible, and the text stack (shaping, BiDi) is exactly the part it never built.

---

# rhun: evaluation as a model for an asm+Bayān editor

Shallow clone, HEAD `df7b4a6`, a single commit visible. All sizes below come from `wc -l` on `git ls-files`.

## 1. What it is

rhun (README.md) is a desktop code editor aimed at working alongside coding agents. It has tabs, syntax highlighting, find/replace, optional Vim mode, a built-in terminal, git, fuzzy search, an agents panel (Claude Code, Codex and others), a debugger (DAP), notebooks, a remote mode and an extension system. MIT license.

**Language.** Almost entirely hand-written x86-64 assembly (GNU as, Intel syntax). There are 479 `.s` files repo-wide and `src/` totals 518,792 lines. Python is used only for tools and tests (297 `.py` files). There is no Rust, no C core, and no crates.

**Size by top-level area of `src/`:**
- `app` 460,728
- `plat` 23,884 (`keysyms.s` alone is 7,134 lines of data)
- `win` 8,679
- `wasm` 8,550 (a WASI runtime for extensions)
- `img` 5,738 (PNG, JPEG, GIF, BMP, QOI decoders)
- `mac` 5,165
- `gfx` 3,707
- `ui` 2,341
- top-level runtime files 11,880 (`rhun.inc` 5,123, `json.s` 1,312, `lib.s` 1,101, `sys.s` 1,072, `loop.s` 169, …)

Outside `src/`: `runtime/syntax` has 128 grammar files totalling 1,548 lines, and `tests/` has 816 files.

**Platforms and build.**
- **Linux x86-64:** `build.sh` runs `as` and `ld -static -nostdlib`. No dynamic linker, no libc. X11 and Wayland clients are written directly against the unix-socket wire protocols (`src/plat/x11.s` 4,936, `src/plat/wayland.s` 4,063; "no libwayland").
- **macOS arm64:** `tools/build-mac.sh` passes each x86 source through `tools/arm64.py` (2,386 lines). The script maps x86 registers and flags onto AArch64 and keeps the x86 machine model, so the x86 sources remain the single source of truth. `src/mac` (5,165) is native AArch64 and covers the entry point, Linux-syscall emulation on libSystem (`mac/linux.s` 959) and AppKit (`cocoa.s` 2,940). Linked frameworks: AppKit, QuartzCore, IOSurface, CoreServices, Carbon, Security.
- **Windows x64:** `tools/build-windows.py` (251) needs only LLVM and builds import libraries from `.def` files. `src/win` holds the Win32 window, DIB presentation and file watching.

**External dependencies.** None in the Cargo or npm sense. There is no text shaper, no FreeType, no GPU API, no tree-sitter, no rope library and no async runtime. The only bundled asset is a subset of Iosevka Fixed (`assets/fonts/IosevkaFixed-Regular.ttf`, 262,800 bytes).

## 2. Architecture by subsystem

| Subsystem | Files | LOC | Notes |
|---|---|---|---|
| Runtime (syscalls, mem, loop, strings, json, ini) | `src/*.s`, `rhun.inc` | 11,880 | event loop on fd watchers and timers, `g_dirty` flag |
| Text buffer + undo | `app/doc.s`, `docselection.s`, `docranges.s`, `docmultiedit.s`, `docbatch.s`, `edtape.s` | 3,400 | gap buffer, line index, undo/redo records with grouping, edit tape for position mapping |
| Editing, multi-cursor, keys, gutter | `app/editor*.s`, `selrange.s`, `gutter.s`, `keys.s` | 14,675 | `editor.s` 4,740; `editorsel.s` 1,789 (multiple selections) |
| Wrap + folding | `app/wrap.s`, `fold.s` | 2,606 | soft wrap breaks after spaces |
| Find/replace + project search | `app/find.s`, `filesearch.s`, `results.s` | 5,286 | `find.s` alone is 1,153; substring search with SSE2 |
| Syntax highlighting | `app/syntax.s` + `runtime/syntax/*.syn` | 1,780 + 1,548 | declarative keyword/region grammars, per-line tokenizer with carried state; no tree-sitter |
| Fonts, raster, canvas, icons | `src/gfx` | 3,707 | `font.s` 1,258, `raster.s` 356, `canvas.s` 854 |
| Immediate-mode UI | `src/ui/ui.s` | 2,341 | metrics, hit testing, widgets |
| Platform: Linux | `src/plat` | 23,884 | X11, Wayland, XIM, xkb, xcursor, keysyms |
| Platform: macOS / Windows | `src/mac` / `src/win` | 5,165 / 8,679 | |
| Extensions + language features | `app/ext*.s`, `langfeat.s`, `semtok.s`, `complete.s`, `hovercard.s`, `inlay.s`, `vtext.s`, … | 67,085 | LSP is **not** in-core (see below) |
| Vim | `vim.s`, `vimmulti.s` | 5,767 | |
| Snippets | `snippet*.s` | 15,146 | |
| Terminal | `term*.s` | 10,359 | xterm emulator |
| Git / SCM / diff / review | `git*.s`, `scm*.s`, `diff*.s`, `review.s`, `r*.s`, `wsdiff*.s` | 33,224 | |
| Agents / Claude / AI | `agent*.s`, `claude*.s`, `ragent.s`, `aictl.s`, … | 145,420 | the largest single area |
| Debugger (DAP) | `dap*.s`, `debug*.s`, `bp.s` | 18,732 | |
| Notebook, markdown, remote, tests UI | | 8,147 / 9,334 / 9,365 / 11,523 | |
| WASM runtime, image decoders | `src/wasm`, `src/img` | 8,550 / 5,738 | |

**Buffer.** `doc.s` describes itself as "gap buffer, line index, undo/redo, file io". Its API includes `raw_insert`/`raw_delete`, `gb_move_gap`, `doc_range` (returns contiguous bytes, copying into scratch when the range spans the gap), per-line syntax states with a validity watermark (`svalid`, lines 708–760), and `new_record` for undo grouping (line 769). There is no rope or sum tree. Columns count display cells: `cp_width` (doc.s:1768) returns 1 or 2 from a wide-range table and never 0.

**LSP.** The editor has no in-core LSP client; no `textDocument/` string appears in `src`. `langfeat.s` asks "providers" over rhun's own line protocol (`docs/extensions/v1.md`, `v1.1.md`). The external pack `rhun-editor/lsp` (`docs/extensions/v1.1.md:2893`) does the LSP translation and is not part of this repo.

**Rendering.** Everything is drawn in software. `canvas.s` describes a "software canvas: 32-bit XRGB target, clip stack, rects, rounded rects, alpha masks", and `raster.s` is a scanline coverage rasterizer with signed-area accumulation. Presentation per platform:
- **macOS:** draws into a rotation of 3 IOSurfaces set as the layer's contents (`cocoa.s:4,21,405–472`).
- **Wayland:** `wl_shm` with `damage_buffer` (`wayland.s:1690`).
- **Windows:** DIB (`win/window.s` header).
- **X11:** no MIT-SHM reference found, so presentation is probably PutImage. Not verified.

There is no GPU code and no glyph atlas texture. Glyphs are rasterized into a per-face hash cache keyed by codepoint (`face_glyph(face, cp)`, `font.s:660`).

## 3. BiDi and complex scripts

**Nothing exists.**
- A repo-wide search for bidi, rtl, right-to-left, harfbuzz, shaping, arabic, hebrew and grapheme finds only two kinds of hit:
  - code that *strips* bidi control characters from untrusted text (`agents.s:1502`, `agentrows.s:732`, `claude_dlg2.s:21`, `extproto.s:3666`, `docs/extensions/v1.md:446`)
  - X keysym names (`plat/keysyms.s:5086ff`).
- `font.s` reads only `cmap` (format 12 or 4), `glyf` outlines and advances. It does not touch GSUB, GPOS or kern, and CFF fonts are not supported (`font.s:1235–1237`).
- Text drawing (`text_draw`, `font.s:1047`) walks codepoints, maps each one to one glyph and draws left to right.

**Answers to the concrete questions:**
- **Does Arabic shape correctly?** No. The bundled Iosevka subset excludes U+0600–06FF (`assets/fonts/README.md`), so Arabic comes from fallback fonts (`fallback_paths`, `font.s:1208`; on macOS "Arial Unicode"). Without GSUB, every letter renders in its isolated form, in logical order, drawn left to right. Harakat get a full cell of their own because `cp_width` never returns 0.
- **Does the cursor move visually or logically?** Logically, by byte and codepoint, over a monospace cell grid (`doc_col_of`, `vt_doc_col`).
- **Are mixed-direction selections handled?** No. Selections are contiguous logical byte ranges drawn as ranges of columns.

For the owner's requirements, rhun contributes nothing to shaping, BiDi reordering or the visual-cursor model. Those must be designed from scratch: either UAX #9 plus a shaper (HarfBuzz via C, or a home-made OpenType GSUB/GPOS engine), or the platform's CoreText/DirectWrite. rhun's choices (monospace cell grid, one glyph per codepoint, cache keyed by codepoint) are exactly the ones that would have to change. A BiDi-capable design needs caching per run and per glyph id, plus a line layout that maps logical positions to visual positions.

## 4. Performance techniques worth copying

- **Whole-frame software rendering kept cheap:**
  - a dirty flag (`g_dirty`, `loop.s:13,98`): it draws only when something changed, and the loop records pass and frame counts for an idle baseline
  - triple-buffered IOSurfaces on macOS, so the app never waits on the compositor
  - Wayland `damage_buffer`
- **Glyph cache:** a hash table per face (`font.s:640–742`), with fallback fonts opened lazily (`fb_state`).
- **Incremental syntax highlighting:** per-line tokenizer states stored in the line index, invalidated from the edited line onward with a validity watermark (`doc.s:708–760`). A line-oriented grammar is far cheaper than tree-sitter.
- **Gap buffer plus line-start array:** a simple structure, and `doc_contiguous` gives the whole text as one span for search.
- **Bounded external work:** extensions are separate processes whose I/O is metered "within the frame budget" (`ext.s` header; `extbudget.s`). Requests are deferred and debounced, e.g. semantic tokens fire 150 ms after edits (`semtok.s` header).
- **Startup:** a static binary with no dynamic linker on Linux, assets embedded through `tools/gen-assets.sh`, and grammars registered but parsed on first use (`syntax.s:766`). Measurement scripts live in `tools/startup-stats-*.py`. The repo contains no committed startup or memory numbers.

## 5. Minimal rewrite: essential and droppable

**Essential, as it exists here:**
- runtime: 11.9k
- buffer + undo: 3.4k
- editing + multi-cursor + keys + gutter: 14.7k
- wrap + fold: 2.6k
- in-file find: about 1.2k
- syntax: 1.8k plus grammars
- gfx + ui: 6.0k
- one platform: macOS about 5k plus shared plat bits, or Wayland about 4k plus xkb/xim about 1.5k
- app shell: part of `app.s` (7.3k)
- an LSP client: absent here. A minimal in-process JSON-RPC client is roughly 3–6k lines of asm by analogy with `extproto.s`; that figure is an estimate, not a measurement.

**Total:** roughly **45–55k lines of asm**. The pieces that exist sum to about 50k before trimming.

**Droppable:** agents/AI (145k), extensions/WASM beyond LSP (most of 67k plus 8.5k), snippets (15k), terminal (10k), git/SCM (33k), debugger (19k), notebooks/markdown/remote/tests UI (about 38k), image decoders (5.7k) and Vim (5.8k). Together that is about 89% of `src`.

**Missing and must be added for the owner's goals:** a shaper, a BiDi algorithm, grapheme segmentation, and cursor and selection logic that understands visual order. rhun has no code to copy for any of these.

## 6. Notes for an assembly-heavy implementation

- This is the existence proof. A full editor plus terminal, git and protocol stacks exists at about 0.5M lines of hand-written asm, with a static Linux binary, raw-socket X11/Wayland clients, a TrueType rasterizer and PNG/JPEG decoders.
- **Portability trick:** write x86-64 once and translate it mechanically to AArch64 (`tools/arm64.py`). It keeps the x86 register and flag model, emits flags only where they are read, and calls helpers for `rep movsb` and 128-bit division (`src/mac/rt.s`). Only entry points, syscalls and windowing are native per OS.
- **SIMD is light.** About 16 lines in `src` use pcmpeqb, pmovmskb or pshufb; examples are the 16-byte candidate scan in `str_find` (`lib.s:167,309–312`) and a few lines in `canvas.s`. There is no AVX. Float math for outlines uses scalar SSE (`movss`, in `font.s`).
- **Platform-specific parts:** the windowing and input layers (`plat/`, `mac/`, `win/`), presentation (IOSurface, wl_shm, DIB), font paths (`font.s:1208ff`), keychain/credential storage, and file watching. Everything else is shared.
- **For Bayān:** the parts that would benefit most from a higher-level language than asm are the ones rhun lacks (OpenType GSUB/GPOS, UAX #9, UAX #29) and the large protocol and UI layers. The rasterizer, canvas blits and buffer primitives are the natural asm or SIMD kernels.

Also noted: the X11 client shows no MIT-SHM usage (unverified), and no committed startup or RSS figures were found.

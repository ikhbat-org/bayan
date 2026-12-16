<!-- Research worker report, 2026-12-08, read-only audit. Raw; not edited. -->


1. zed-mini is a macOS-only (Apple Silicon) fork of Zed 0.80 (a 2023 build using the old gpui 1), written in Rust with Metal shaders. The crates linked into the app total 140,836 lines; the editor core is about 75–80k lines of non-test Rust.
2. There is no full BiDi support. CoreText shapes Arabic and reorders mixed-direction text when painting, but caret positioning, click hit-testing and selection painting assume glyphs run left to right in logical order. Cursor movement is logical and moves one character at a time (not by grapheme), and line wrapping measures each character separately, so Arabic wrap widths are wrong.
3. Ideas worth copying: the rope built on a sum-tree, the display map built as a stack of layers, incremental tree-sitter parsing, a line-layout cache kept between two frames, a glyph atlas with 4×4 subpixel positions, and Metal draw calls batched by primitive type.
4. Can drop: collaboration, the CRDT, multi-buffer, Copilot suggestions, block decorations, RPC/database, and most of the workspace UI. A Bayān rewrite of the essential core might be 25–40k lines; that figure is my estimate, not a measurement.
5. There is no hand-written assembly and no SIMD; everything platform-specific is in `gpui/src/platform/mac` (7,674 lines).

---

# zed-mini evaluation

## 1. Identity, size, build, dependencies

zed-mini is a personal fork of Zed with AI, terminal, plugins, collaboration, telemetry, auto-update and git/libgit2 removed (README.md). It says it is "Currently macOS Apple Silicon only". The version is `0.80.0` (`crates/zed/Cargo.toml`), which is early-2023 Zed using the original gpui. The clone is shallow (HEAD `1dfb550`, 2026-06-07).

- **Languages:** Rust (358 `.rs` files, 177,505 lines tracked), Metal (`shaders.metal` 420 lines plus `shaders.h` 126), tree-sitter queries (95 `.scm` files), and TypeScript theme generators (`styles/`, 6,654 lines).
- **Build:** a Cargo workspace (`Cargo.toml`, 62 member crates). `crates/gpui/build.rs` (225 lines) runs bindgen on libdispatch and compiles the Metal shaders.
- **What actually ships:** the README overstates the removal. The crates `collab` (17,090), `collab_ui`, `terminal`, `terminal_view`, `vim` (5,562), `plugin_runtime`, `live_kit_*`, `auto_update`, `diagnostics` and `feedback` are still tracked but not reachable from the `zed` binary's dependency graph. The 47 reachable crates total **140,836 lines**. `client`, `rpc` and `call` are still linked in as leftover collaboration plumbing.
- **External dependencies (from crate manifests):**
  - Shaping and rasterization: CoreText through `core-text 19.2`, plus a fork of `font-kit` (zed-industries rev `8eaf7a9`). No HarfBuzz, rustybuzz, swash or cosmic-text in the app's text path. `rustybuzz` and `unicode-bidi` appear in Cargo.lock only as transitive dependencies of `usvg` (SVG icons) and `idna`.
  - GPU: `metal 0.21`. Atlas packing: `etagere 0.2`. Icons: `resvg`/`usvg`/`tiny-skia 0.14/0.5`.
  - Syntax: `tree-sitter 0.20` (patched to rev `c51896d`) plus about 20 grammar crates.
  - Async: `smol 1.2`, a forked `async-task`, and `postage`. The foreground executor runs on GCD through `dispatch_async_f` (`platform/mac/dispatcher.rs`).
  - LSP: `lsp-types 0.91`. Files: `ignore`. Persistence: SQLite through `sqlez`.
  - No rope crate: the rope and sum-tree are written in-house.

## 2. Subsystems

All counts are `wc -l` of tracked source, including inline tests unless noted.

| Subsystem | Location | LOC | Notes |
|---|---|---|---|
| B-tree (SumTree) | `crates/sum_tree` | 2,056 | `sum_tree.rs` 1,135, `cursor.rs` 713; TREE_BASE 6 (2 in tests) |
| Rope | `crates/rope` | 1,741 | chunks are `ArrayString` with CHUNK_BASE 16; tracks UTF-8/UTF-16/Point |
| Text buffer + undo | `crates/text` | 4,667 (764 tests) | CRDT built from Fragments and Lamport clocks; `History`/`Transaction`, `undo`/`redo`/`group_until` at `text.rs:1131-1212` |
| Language buffer + syntax | `crates/language` | 10,570 (2,226 tests) | `buffer.rs` 2,955, `syntax_map.rs` 2,762 (incremental tree-sitter, injections), `proto.rs` 560 |
| Grammar configs/queries | `crates/zed/src/languages` | 6,035 (2,979 `.scm`) | 128 files |
| Editor (all) | `crates/editor` | 35,155 (about 6,600 tests) | `editor.rs` 7,199, `multi_buffer.rs` 5,104, `element.rs` 2,592 |
| Display map | `editor/src/display_map*` | 7,500 | fold 1,749, block 1,664, wrap 1,354, tab 597, suggestion (Copilot) 827, root 1,709 |
| Multi-cursor | `selections_collection.rs` | 862 | plus selection operations in `editor.rs` |
| Motion | `movement.rs` | 694 | |
| UI framework | `crates/gpui` (minus platform) | about 22,300 | `app.rs` 7,247, `presenter.rs` 1,156, `text_layout.rs` 781, `scene.rs` 609, elements |
| macOS platform | `gpui/src/platform/mac` | 7,292 | window 1,506, Metal renderer 1,263, platform 1,116, fonts 663+395, atlas 172, sprite cache 164 |
| LSP client | `crates/lsp` | 936 | JSON-RPC over stdio |
| LSP glue | `project/src/lsp_command.rs` | 1,201 | inside the `project` crate (15,497 total; `project.rs` 6,661, `worktree.rs` 3,948) |
| Search/replace | `crates/search` | 2,096 | buffer 970, project 1,079 |
| Filesystem/watch | `crates/fs`, `fsevent` | 1,278 + 502 | |
| Settings/theme | `crates/settings`, `theme` | 1,823 + 1,164 | |
| File tree | `crates/project_panel` | 1,972 | |
| Workspace/panes | `crates/workspace` | 10,215 | |
| Git | `crates/git` | 364 | diff hunks only (`diff.rs` 354) |
| Extensions | `plugin_runtime` | 773 | not linked |

How complex each part is:

- **Buffer and undo.** Undo is built on the CRDT: each operation carries a Lamport timestamp, and the CRDT types (`Fragment`, `InsertionFragment`, `Lamport`, `clock::Global`) appear 110 times in `text.rs`. A single-user editor does not need any of this.
- **Display map.** A stack of coordinate transforms over the rope: buffer → suggestion → fold → tab → wrap → block. Each layer is its own SumTree with an edit `Patch` (`text/src/patch.rs` 594) that it passes up to the next layer.
- **Rendering.** `renderer.rs` makes one pass per primitive type: `render_shadows`, `render_quads`, `render_sprites`, `render_paths`, `render_underlines`, `render_images`, `render_surfaces` (lines 468–1050), drawn layer by layer. The window redraws by calling `setNeedsDisplay` (`window.rs:412`).

## 3. BiDi and complex scripts

Searching for `bidi|rtl|right-to-left|harfbuzz|rustybuzz|swash|cosmic|directwrite|grapheme|arabic|hebrew` finds nothing in the source apart from OpenType selector constants in `fonts/open_type.rs` and an RTF terms file.

- **Shaping: yes, through CoreText.** `MacFontSystem::layout_line` (`platform/mac/fonts.rs:302-409`) builds one `CFMutableAttributedString` per display line with font attributes, calls `CTLine::new_with_attributed_string`, and copies out each glyph run's glyphs, positions and `string_indices`. CoreText applies BiDi and Arabic joining internally, so Arabic letters join and RTL runs come out positioned visually. This depends entirely on CoreText.
- **Caret and hit-testing: logical, so wrong for RTL.**
  - `Line::x_for_index` (`text_layout.rs:224`) returns the x of the first glyph, in run order, whose `index >= index`. `index_for_x` (`:255`) scans glyphs backwards and returns the first one with `position.x <= x`. Both assume x grows with the logical index, which is false inside RTL runs.
  - The caret is drawn at `x_for_index(cursor_column)` (`editor/element.rs:807-809`).
- **Movement: logical, by code point.** `movement::left`/`right` (`movement.rs:6-25`) move the column by ±1 and then call `clip_point`, which only snaps to a UTF-8 char boundary (`rope.rs:1368`). Movement is not by grapheme or visual position, so combining marks (harakat) are crossed one at a time.
- **Selections.** A selection is one logical range painted as a single rectangle per row from `start_x` to `end_x` (`element.rs:1125-1132`, `HighlightedRange` at `:2307`). There is no splitting into visual segments, so mixed-direction selections paint the wrong area.
- **Wrapping.** `LineWrapper::width_for_char` (`text_layout.rs:617-655`) lays out each character on its own and caches its width. Contextual Arabic glyph widths are not respected, and the only break opportunity is a space.

To meet your BiDi requirement you would have to design it from scratch: UAX #9 level runs, visual↔logical maps for each line, cursor affinity at run boundaries, and selections split into visual segments. Nothing here can be reused.

## 4. Performance techniques worth copying

- **SumTree with monoid summaries** (`sum_tree.rs`). One B-tree serves the rope, fold, wrap, block and selections, and gives O(log n) seeks by any dimension (bytes, UTF-16, rows). This is the core idea to port.
- **Rope chunks** are fixed-capacity inline strings (`ArrayString<{2*CHUNK_BASE}>`) inside SmallVecs. They are cache-friendly and avoid per-node heap allocation.
- **Layered display map.** Each layer keeps a snapshot and passes only edit `Patch`es upward, so a single keystroke re-wraps only the affected rows. Wrapping runs on a background task (`wrap_map.rs`).
- **Line layout cache** (`text_layout.rs:22-47`). Two `HashMap`s (`prev_frame`, `curr_frame`) are swapped in `finish_frame`. Lines that did not change are not reshaped, and lines no longer on screen drop out after one frame.
- **Glyph atlas.** Glyphs are keyed by `(font, glyph, size, subpixel_variant)` with 4×4 subpixel variants (`sprite_cache.rs:86-91`), packed with etagere (`atlas.rs`). Each primitive type is drawn with one instanced draw per layer.
- **ASCII fast path.** A 128-entry width table (`text_layout.rs:466`).
- **Incremental tree-sitter** with reparsing in the background (`syntax_map.rs`).
- **Snapshots.** Immutable, cheaply cloned snapshots let background threads read the buffer without locks.

## 5. Minimal rewrite: what to keep, what to drop

**Essential (non-test lines as they exist here):**

| Part | LOC |
|---|---|
| sum_tree | 2,056 |
| rope | 1,741 |
| text (CRDT included) | about 3,900 |
| language (buffer, syntax_map) | about 8,300 |
| lsp | 936 |
| lsp_command | 1,201 |
| editor (no tests) | about 28,500 |
| gpui (no tests) | about 28,700 |
| fs | 1,278 |
| settings | 1,823 |
| buffer_search | 970 |
| **Total** | **about 79,000** |

Add about 2–4k for a slimmed project/worktree and file loading.

**Droppable:**
- `multi_buffer` (5,104; multi-file excerpts), `suggestion_map` (827; Copilot), `block_map` (1,664; inline diagnostics)
- the CRDT in `text`: replace with a plain undo log
- `language/proto.rs`, `rpc`, `client`, `call`, `sqlez`
- `workspace` (10,215) beyond simple panes, `project_panel`, `file_finder`, `command_palette`, the theme selectors, `journal`, `welcome`, `git`
- most of gpui's general-purpose element framework (`app.rs` alone is 7,247)

Without those, a single-buffer editor on a purpose-built renderer would probably come to 25–40k lines of Bayān. That is my estimate, not a measurement. It excludes BiDi, which has no counterpart here, and tree-sitter (C) and grammars, which you would link rather than rewrite.

## 6. Notes for an assembly-heavy implementation

- No hand-written assembly. No `.s`/`.asm` files, and `std::arch`/`asm!`/SIMD intrinsics do not appear anywhere in the Rust sources.
- The hot paths are pointer-chasing B-tree seeks, UTF-8↔UTF-16 conversion (`StringIndexConverter`, `fonts.rs:451-480`), and newline/char counting in rope chunks. Chunk counting (newlines, UTF-16 units) is the obvious place for NEON SIMD.
- Everything platform-specific is in `gpui/src/platform/mac` (7,674 lines including `platform/test.rs` and `event.rs`): Cocoa windowing through objc `msg_send!`, CoreText shaping, CoreGraphics rasterization, Metal, GCD, FSEvents. Porting means replacing shaping, rasterization, the GPU layer, windowing and the dispatcher together. Shaping goes through the platform library, not a portable shaper; you would need HarfBuzz or your own shaper plus a UAX #9 implementation to run anywhere other than macOS, or to get consistent BiDi.
- The 20+ tree-sitter grammars are C sources compiled by `cc` in each grammar crate. They link from C without Rust, which suits a Bayān→C toolchain.

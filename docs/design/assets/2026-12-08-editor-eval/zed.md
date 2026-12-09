<!-- Research worker report, 2026-12-08, read-only audit. Raw; not edited. -->


Summary:
1. Zed (commit bfd215d, 2026-12-08) is about 1.9M lines of Rust in 257 crates, built with Cargo, running on macOS, Linux (Wayland/X11), Windows, web and iOS. Most of that is AI, collaboration and UI code, not the editor core.
2. The text core is small and worth copying: `sum_tree` (3.5K), `rope` (4.4K, 128-byte chunks with u128 bitmaps), `text` (6.7K), `lsp` (2.9K). The core plus a single-platform shell comes to roughly 60–90K lines of non-test code.
3. Shaping is delegated per platform: CoreText on macOS, DirectWrite on Windows, cosmic-text (harfrust + swash) on Linux. Arabic and Hebrew glyphs shape correctly on all three.
4. BiDi is only partial. Cursor movement is logical (column ± 1), and the cursor-position functions assume glyph order matches text order. A code comment says full BiDi line breaking (UAX #9) is missing. There is no visual cursor movement and no visually correct selection across mixed-direction text.
5. There is no hand-written assembly and no SIMD intrinsics. Platform-specific code is about 57K lines (windowing, GPU, fonts), with GPU shaders in Metal, WGSL and Direct3D 11.

# Zed repository evaluation

## 1. What it is

Zed is a multi-platform GPU-rendered code editor written in Rust, measured at commit bfd215d (2026-12-08), shallow clone. `git ls-files` lists 4,404 files, 3,305 of them under `crates/`. Tracked `crates/**/*.rs` totals 1,895,336 lines across 257 crates. The build is Cargo (`Cargo.toml`, `rust-toolchain.toml`) plus Nix (`flake.nix`).

Platform crates: `gpui_macos` (12,392 lines), `gpui_apple` (5,659, shared Metal and CoreText), `gpui_linux` (17,731, Wayland and X11), `gpui_windows` (11,217) with `gpui_d3d11` (2,835), `gpui_wgpu` (7,279, used on Linux), `gpui_web` (8,109) and `gpui_ios` (3,705).

The largest crates are dominated by non-editor features. Lines per crate: editor 194,856 (of which `editor_tests.rs` is 53,211), project 131,144, gpui 116,395, agent_ui 106,031, agent 95,216, workspace 58,725, git_ui 54,404, vim 49,653, collab 47,705.

External dependencies (workspace `Cargo.toml`):
- **Parsing:** `tree-sitter` (git rev cf5d3a6) with about 20 `tree-sitter-*` grammars.
- **Text:** `unicode-bidi` 0.3.18, `unicode-segmentation`, `unicode-width`, `unicode-script`, `icu_segmenter` 2.3.
- **Fonts:** `swash` 0.2.6, a forked `font-kit` (zed-industries), `core-text` 21, `objc2-core-text`. `cosmic-text` 0.19 is pulled in by `gpui_wgpu`, and `Cargo.lock` adds `harfrust` and `skrifa`.
- **GPU and graphics:** `wgpu` 31, Metal via objc2, `etagere` (atlas allocation), `resvg`.
- **Async:** `async-task`, `futures`, `smol`, `tokio` (network side only).

The rope and sum tree are in-house crates; there is no ropey or similar library.

## 2. Architecture by subsystem

| Subsystem | Location | LOC (non-test where noted) | Notes |
|---|---|---|---|
| Sum tree (B+ tree with summaries) | `crates/sum_tree` | 3,529 | `TREE_BASE` 6 (2 in tests); `cursor.rs` 856, `tree_map.rs` 531 |
| Rope | `crates/rope` | 4,430 | `chunk.rs` 1,249: up to 128-byte chunks with u128 bitmaps for chars, UTF-16, newlines, tabs |
| CRDT text buffer, anchors, undo | `crates/text` | 6,727 | `text.rs` 3,872, `anchor.rs`, `locator.rs`, `patch.rs`; undo is CRDT operation-based |
| Language buffer and syntax | `crates/language` | 20,309 | `buffer.rs` 6,299, `syntax_map.rs` 2,363 (tree-sitter, with language injections) |
| Grammars and queries | `crates/languages` | 17,154 | Rust glue plus `.scm` query files |
| Multi-buffer | `crates/multi_buffer` | 10,637 | Excerpts from many buffers; droppable for a mini editor |
| Display map | `crates/editor/src/display_map*` | about 20,000 | `display_map.rs` 4,937, block 5,832, inlay 2,706, fold 2,569, tab 2,251, wrap 2,131 |
| Editor (ops, selections, element) | `crates/editor` | 137,365 non-test files | `element.rs` 14,865, `editor.rs` 13,462, `selections_collection.rs` 2,064, `movement.rs` 1,648, `selection.rs` 2,822, `columnar_selection.rs` 2,852 |
| Search and replace | `crates/search` | 17,787 | Buffer and project search panels |
| LSP client | `crates/lsp` | 2,938 | JSON-RPC over stdio; the protocol logic (completions, hovers and so on) is in `project` |
| Project, worktree, fs | `project`, `worktree`, `fs` | 131,144 / 17,312 / 10,891 | Includes remote, collaboration and language-server management |
| UI framework | `crates/gpui` | 114,060 | `window.rs` 12,433, `div.rs` 6,019, `taffy.rs` 1,645, `scene.rs` 1,475 |
| Text system (common) | `gpui/src/text_system*` | about 7,200 | `line_wrapper.rs` 2,179, `line.rs` 1,969, `line_layout.rs` 1,388, `text_system.rs` 1,644 |
| macOS text | `gpui_apple/src/text_system.rs` | 1,333 | CoreText `CTLine` per line |
| Windows text | `gpui_windows/src/direct_write.rs` | 2,499 | `IDWriteTextLayout` |
| Linux text | `gpui_wgpu/src/cosmic_text_system.rs` | 1,953 | cosmic-text `ShapeLine` with `Shaping::Advanced` |
| Rendering | `metal_renderer.rs` 1,897 + `shaders.metal` 1,354; `wgpu_renderer.rs` 3,258 + `shaders.wgsl` 1,507; `gpui_d3d11` | | Instanced primitives, glyph atlases (`metal_atlas.rs` 953, `wgpu_atlas.rs` 1,093) |
| Windowing and input | e.g. `gpui_macos/src/window.rs` 4,498, `keyboard.rs` 1,508; Wayland `client.rs` 3,542; X11 `client.rs` 3,224 | | |
| Git | `git` 10,395, `git_ui` 54,404, `buffer_diff` 4,404 | | Optional |
| Settings, theme | `settings` 9,476, `settings_content` 13,120, `theme` 5,938 | | |
| Extensions | `extension_host` 14,632, `extension` 2,978 | | WASM-based; droppable |

## 3. BiDi and complex scripts

Shaping is delegated entirely to platform or library shapers:
- **macOS:** CoreText `CTLine` built from an attributed string (`gpui_apple/src/text_system.rs:567-664`).
- **Windows:** DirectWrite. It reads `glyphrun.bidiLevel` to detect right-to-left runs and handles glyphs that extend leftwards (`direct_write.rs:1506-1544`), and maps UTF-16 to UTF-8 offsets "in any order, since right-to-left runs" (`direct_write.rs:1623`).
- **Linux:** cosmic-text `ShapeLine::new(..., Shaping::Advanced)` (`cosmic_text_system.rs:736-740`). It uses `unicode_bidi::bidi_class` only to split at paragraph separators (`:912`), and has tests named `shape_text_with_mixed_direction_paragraphs` (`:1453`), which mirrors an earlier crash, and `layout_line_with_mixed_direction_paragraphs` (`:1566`).

So Arabic joining and ligatures, and Hebrew, should render shaped and visually reordered within a line on all three platforms, because the shapers do the reordering.

The editor side is logical-order only:
- **Cursor movement:** `movement.rs:39-74` `left`/`right` just change the column by one and clip. Left and right arrows move logically, not visually.
- **Cursor and click positions:** `line_layout.rs:250-306` `index_for_x`, `closest_index_for_x` and `x_for_index` scan glyphs assuming the byte index rises with x. On a right-to-left run (descending indices, per `line.rs:1756`) these return wrong positions. The caret lands at the run edge, and a click inside the run maps to the wrong character.
- **Wrapping:** `line_layout.rs:432` says: "Workaround for the lack of complete UAX #9 support." Wrapping handles right-to-left text by segment detection only (test `test_wrap_right_to_left_text`, `:1223`).
- **Selections:** selections are byte ranges painted as contiguous x-spans. Nothing splits a mixed-direction selection into visual pieces. The "right-to-left" hits in `editor_tests.rs:12678` and `15704` refer to selection direction (reversed head and tail), not script direction.
- **Docs:** grep finds "rtl" or "bidi" only in `docs/src/extensions/languages.md` and `key-bindings.md`, with no Arabic or Hebrew guidance.

Verdict: shaping is correct, visual cursor movement is absent, mixed-direction selection and hit-testing are broken, and there are no UAX #9 paragraph levels in the editor. This is the subsystem the Bayān editor would have to design itself rather than copy.

## 4. Performance techniques worth copying

- **Sum tree as the universal index.** The rope, CRDT fragments, the display-map layers (fold, tab, wrap, inlay, block) and selections all use one B+ tree with summaries and `Dimension` seeks. Coordinate conversion between layers is O(log n). This is the key design idea.
- **Bitmap rope chunks.** Chunks of up to 128 bytes carry u128 bitmaps for char boundaries, UTF-16 boundaries, newlines and tabs (`rope/src/chunk.rs:9-32`). Offset, point and UTF-16 conversion uses popcount and shifts, with no scanning. This maps naturally to assembly (POPCNT/LZCNT on x86, CNT/CLZ on ARM).
- **Layered display map with edits passed through.** Each layer turns input edits into output edits (`text/src/patch.rs`), so a keystroke re-wraps only the affected rows. Wrapping runs on a background thread (`wrap_map.rs`).
- **Line-layout cache reused across frames.** `LineLayoutCache` keeps `previous_frame` and `current_frame` (`line_layout.rs:669-745`). Lines shaped last frame are reused, and only visible rows are shaped.
- **Incremental tree-sitter.** `syntax_map.interpolate` on edit, then reparse in the background, waiting synchronously for at most 1ms before using the stale tree (`language/src/buffer.rs:1115`, `1256`).
- **GPU batching.** The scene sorts primitives into `PrimitiveBatch`es (`scene.rs:372`, `806`). The renderer draws instanced quads, shadows, sprites and paths from a pooled instance buffer (`metal_renderer.rs:46-47`, 256MB maximum). Glyphs are rasterized once into an etagere-packed atlas.
- **Frame pacing.** There is a dedicated macOS display-link driver (`gpui_macos/src/display_link.rs`, 598 lines).

## 5. Minimal rewrite scope

- **Essential (non-test, as measured):** sum_tree 3.5K, rope 4.4K, text 6.7K, language core (buffer plus syntax_map plus query glue) about 12K of 20.3K, lsp 2.9K plus perhaps 5–8K of protocol handling pulled out of `project`. On the editor side: fold, tab and wrap maps about 7K, movement and selections about 6.5K, the core of `editor.rs` and `element.rs` (likely 10–15K of their 28K), and buffer search (a small part of `search`). Add a single-platform text system, renderer, atlas and window: about 12–15K on macOS. Of gpui, only the executor, scene, text system and input dispatch (perhaps 15–25K of 114K) are needed, not the Taffy layout engine or the element framework.
- **Droppable:** agent*, collab*, edit_prediction*, git*, vim, extension_host, remote*, debugger, terminal, repl, multi_buffer, the block and inlay maps (about 8.5K), settings_ui, sidebar, sandbox_*, project_panel (a simple file list is enough).
- **Estimate:** as it exists here, the essential core is roughly 60–90K lines of Rust for one platform, against 1.9M total. Text, rope and sum_tree (about 15K) is the part most worth porting closely.

## 6. Notes for an assembly-heavy implementation

- No `.s` or `.asm` files are tracked, and there are no `std::arch`/`core::arch`/`_mm_` intrinsics in `crates/*.rs`. The repo-wide grep hits only `crates/google_ai/src/google_ai.rs` and `crates/gpui_web/examples/hello_web/queue_test.rs`, both unrelated.
- The SIMD-like speed comes from u128 bitmap arithmetic in `rope/src/chunk.rs`. That is the clearest hot path for hand-written assembly, along with UTF-8 validation and line counting.
- Platform-specific code is about 57.5K lines across the `gpui_*` platform crates:
  - Windowing and input: objc2/AppKit on macOS, Wayland/X11 with xkbcommon on Linux, Win32 on Windows.
  - Text: CoreText on macOS, DirectWrite on Windows, cosmic-text (swash, harfrust) on Linux.
  - GPU: Metal on macOS (`shaders.metal` 1,354), wgpu/WGSL on Linux (1,507), Direct3D 11 on Windows.
  - Task dispatch: one dispatcher per platform (`gpui_apple/src/dispatcher.rs`, `gpui_linux/src/linux/dispatcher.rs`, `gpui_windows/src/dispatcher.rs`).

  Writing these in assembly is impractical. Calling the OS APIs through C from Bayān, with assembly reserved for rope, search and atlas-upload hot loops, fits the measured split.
- Shaping depends on CoreText, DirectWrite or cosmic-text. A Bayān editor that wants the same BiDi behaviour on every platform would need HarfBuzz (C) plus its own UAX #9 and visual cursor model, which Zed does not provide.

Not covered: startup time (no measurements taken, nothing was run); Taffy is referenced in `gpui/src/taffy.rs` but its Cargo entry was not checked.

# Bayān UI (kit.ui): everything decided so far

Snapshot: 2026-12-09; not maintained. The owner's summary of the kit.ui brainstorm (Oct 25 and Nov 1 chats plus
later notes), saved verbatim. Read with `docs/design/2026-12-09-kit-ui-what-it-takes.md` (the realistic picture),
`docs/bayan-views.md` (markup, V1–V11) and `docs/bayan-library-tiers.md` (`kit.ui` row).

## Goal and background
- Fastest and most memory-efficient UI engine, in the spirit of File Pilot (~2.46 MB standalone exe, built from scratch).
- Successor to Loom (Rust core, C ABI). Loom stalled on text input and was never finished.
- WebView2 rejected (memory). Assembly window shells dropped: window code is written in Bayān with `extern c`.
- Own-rendered UI, not native widgets. The OS layer is only window, input, surface, clipboard.
- Lives in `kit.ui`, not in the language. Platform layer goes through `std.c`.

## Markup
- Canonical form is Bayān markup. XML is only a one-way `bayan import` (migration, designers, LLM output).
- Nov 1 revision: markup is a generic language feature. The `control`/`view`/`slot` keywords from Oct 25 are replaced.
  - `markup target { … }` blocks. `markup` is reserved in round 4, the feature lands in v0.2.
  - Components are `@element` structs. Fields are attributes, so they get types, defaults and `requires` for free.
  - Attributes are always passed by name, so `@element` is exempt from the particle rule.
  - Lowering is syntactic: an element becomes a call, the children block is a borrowed closure, no allocation.
  - `kit.ui` builds a static node table from those calls. `bayan expand` shows the lowering.
  - Each block is bound to one target. Element names resolve only inside the target's vocabulary.
- Line grammar: `name positional name: value flag { children }`, with no commas. Control flow (`if`, `for`, `switch`) and `let` are ordinary Bayān.
- Oct 25 example (the `control` keyword is now superseded):

```csharp
control FilesApp {
    FileModel model
    view {
        Window "Files" dir: .auto {
            Split class: "app" {
                Tree class: "sidebar" bind: model.places
                Tabs class: "main" {
                    List class: "files" bind: model.entries rowHeight: 24px virtual {
                        Column .name class: "name" grows
                        Column .size class: "size"
                    }
                }
            }
        }
    }
}
```

- Primary attribute is written unlabeled (`Window "Files"`, `Column .name`).
- `.name` is target-typed against the row type, so `Column .nmae` is a teaching error.
- Units are required (`24px`, a bare `24` is rejected).
- Bindings are compile-time, not runtime strings.
- Open: flags like `virtual` and `grows` may collide with the `is`/`has`/`can` boolean naming rule.

## Default controls (HTML5 analogs, users can define their own)
- Structure: Window, Box, Split, Tabs, Scroll, Dialog, Menu
- Content: Label, Heading, Image, Icon, Progress
- Input: Button, Checkbox, Radio, Switch, Slider, Select, TextInput, TextArea
- Data: List, Table, Tree, Column
- Built-ins use the same mechanism as custom controls. Only drawing is native.

## Styling: "a Bayan profile of CSS"
- Plain `.css` files. Every Bayān extension must still parse as valid CSS. Rename only if non-CSS syntax is ever needed.
- Four rules: everything resolves at build time, no unbounded recomputation, logical-first, plain CSS syntax.
- Decided:
  1. Logical properties only (`margin-inline-start`, `text-align: start`). No silent `left`/`right` rewrite, because RTL changes meaning. The compiler gives a diagnostic with a suggested fix. Only `width` → `inline-size` is a safe rewrite. Shadow offsets and `translateX` stay physical.
  2. Unsupported CSS warns by default and errors in strict mode, with a plain-English diagnostic and the supported alternative.
  3. Margins add (no collapsing). Inline formatting exists only inside a future `RichText` with `Span` children (Tier 3). Plain `Label` is one shaped text run.
  4. Animate only non-layout properties (`opacity`, `transform`, `color`, `background-color`). `prefers-reduced-motion` disables animation.

| Area | Keep | Cut or defer |
|---|---|---|
| Syntax | rules, nesting (flattened), `var()`, `--custom`, `calc/min/max/clamp`, `@import` | `!important`, `@layer`, `@supports`, `@property`, `env()`, `attr()` |
| Selectors | type, class, `#id`, `*`, descendant/child, `:not :is`, `:first/last/nth-child`, `:hover :focus :focus-visible :active :disabled :checked`, `::placeholder`, `::selection` | `:has()`, sibling combinators, attribute selectors, `::before/::after` |
| Cascade | specificity then source order, inheritance for font/color/direction | everything else |
| Box | border-box always, margin, padding, border, radius, outline, overflow, opacity, z-index | margin collapsing, float, table, multi-column, `contain` |
| Display | flex (all), grid (px, fr, auto, minmax, repeat, gap), block, none; static/relative/absolute/sticky | inline/inline-block, `contents`, `fixed`, named grid areas, subgrid, auto-fill |
| Typography | font-*, line-height, letter-spacing, text-align start/end/center, ellipsis, white-space, overflow-wrap, decoration, tabular numbers, direction | hyphenation, justify, `text-transform`, vertical writing modes |
| Color/effects | hex/rgb/hsl, linear-gradient, box-shadow, 2D transform, cursor, pointer-events, user-select | `color-mix`, `oklch`, `filter`, `backdrop-filter`, `clip-path`, `mask`, 3D |
| At-rules | `@media` (size, color-scheme, reduced-motion), `@font-face`, `@keyframes` | `@container` |

- Typestate maps to pseudo-classes (`:loading`, `:selected`).
- Tailwind-style utility frameworks are excluded. Variable-driven class frameworks and Rasm fit.
- No browser-style reset needed. Three layers:
  1. Engine initial values (margins and padding 0, border-box, `system-ui` font).
  2. Base control style shipped in `kit.ui`, a replaceable dependency. `theme: .none` drops it.
  3. Your CSS.
- Behavior is built in (scrolling, divider hit areas, focus). Appearance is CSS.
- Open question: what to do for third-party stylesheets that go outside the subset. You asked, and the answer was only the warn/strict behavior above.

## XAML lessons
- Adopt: lookless controls with named states; two-pass measure/arrange, bounded to one pass per dirty subtree; resource dictionaries as CSS variables.
- Avoid: all-or-nothing templates (expose `::part(thumb)`), runtime string bindings, a second styling system, dependency-property machinery, XML growing into a language, dialect fragmentation (use editions in `package.byn`).

## Security (from the markup design)
- Content lines are escaped. `Untrusted<string>` is safe as content.
- Attributes take types (`href` takes `Url`).
- Raw output needs `Html.trusted(…) because "…"`.

## Project layout
```
files/
├── package.byn
├── src/{main.byn, model/, ui/{files-app.byn, controls/, dialogs/}}
├── style/{app.css, tokens.css, dark.css, files.css, controls/}
├── assets/{fonts/, icons/}
├── tests/{files-app.test.byn, golden/files-app.png}
└── dist/
```

## Build order (don't repeat Loom)
1. Platform layer (window, events, DPI, vsync, clipboard), Windows first.
2. Renderer: batched quads, glyph atlas, damage-based redraw (zero idle CPU).
3. Layout: flex subset, per-frame arena, virtualized lists.
4. Text shaping (vendored HarfBuzz via `zig cc`) for Arabic.
5. Controls.
6. Text input last: single-line LTR, selection, bidi caret, IME.

## Problem list (necessity, then difficulty)
- Tier 1:
  - retained vs immediate core
  - CSS subset (decided)
  - Windows platform layer
  - Bayān prerequisites (`extern c`, comptime/generators, `rest`, units)
  - markup → node table generator
  - style compiler
  - renderer
  - event routing
  - layout (hard)
  - text rendering and bidi (very hard)
- Tier 2:
  - theming
  - core controls
  - custom control API
  - hot reload
  - clipboard, cursors, file dialogs
  - scrollbars
  - virtualized list/table/tree
  - headless golden-image tests
  - animations
  - popups
  - tabs and split drag-drop
  - text input (very hard)
  - accessibility tree (very hard)
  - style scoping (new)
- Tier 3:
  - hermetic packaging
  - rich text, images, SVG
  - localization via `kit.intl`
  - devtools
  - Linux and macOS backends
  - designer/VS tooling
  - mobile

## Hermetic builds
- Windows is fully feasible.
- Linux needs pinned headers and `dlopen` or dynamic glibc.
- macOS needs a hash-pinned SDK (`extern c` plus `objc_msgSend`).
- Signing and notarization stay outside the reproducible guarantee.
- Loom would be consumed as a hash-pinned prebuilt static lib.

## Still open
- Retained vs immediate. Claude's lean: a hybrid with a static retained node table from markup and immediate-style re-evaluation of dirty dynamic regions. You hadn't answered. File Pilot's real architecture is unconfirmed.
- Style scoping, flag naming vs the boolean rule, and the third-party stylesheet question above.

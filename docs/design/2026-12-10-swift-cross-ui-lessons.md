# Lessons from swift-cross-ui for Bayān, Lawh and Midad

Snapshot: 2026-12-10; not maintained. Asked by the owner: what swift-cross-ui attempts and what Bayān, Lawh and Midad take from it.

Sources: a source-level read of `moreSwift/swift-cross-ui` at `c5f51e5`
(`assets/2026-12-10-swift-cross-ui-source-report.md`, file:line for each claim), the site swiftcrossui.dev, and Neon's review
(`assets/2026-12-10-swift-cross-ui-neon-review.md`). Status: proposals. Bayān items need owner picks; Lawh and Midad items
are asks to those repos (coordination board), which decide them in their own specs.

## What they attempt

A SwiftUI-style API (`App`/`Scene`/`View`, `@State`, stacks, modifiers) over native widgets: AppKit, GTK 4/3, WinUI 3,
UIKit, Android Views. MIT, pre-1.0 (0.2.x), one production user. They keep the native widgets and throw away the native
layout: SwiftCrossUI computes every size and position (SwiftUI's proposal model) and backends place children at absolute
integer positions (`Gtk.Fixed` on GTK). Native widgets give them IME, BiDi shaping and baseline accessibility; they have
no RTL layout, no accessibility API, no animation, no rich text, no keyboard-shortcut API, and test real toolkits by
compilation only.

Lawh draws its own widgets, so swift-cross-ui is not an architectural peer. Its value to us: a layout algorithm to
borrow, and a map of the FFI, event-loop and platform traps waiting once the Swift host is deleted.

## Bayān

| # | Lesson | Proposed action | Cost if skipped |
|---|---|---|---|
| B1 | A runtime loop and a UI loop that share no wakeup end in polling: GTK wakes Foundation every 50 ms (`GtkBackend/Features/Core.swift:42-60`), Android the same. | Spec 027 requirement: the evented runtime exposes a foreign-loop hook (a wakeup fd / `CFRunLoopSource` / Win32 event plus a non-blocking "run ready work" call), with a wakeup-to-fiber latency test. | 50 ms jitter on every LSP reply, file read and timer in Midad. |
| B2 | Callback context leaks: `passRetained` + `takeUnretainedValue` + empty destroy-notify, one leak per main-thread hop (`Core.swift:80-81`); signal boxes passed `passUnretained` risk use after free. | Close the callback lifetime rules (in progress with Fable and Neon): generation-checked index as user data, a registration token whose drop unregisters, destroy-notify mapping, re-entrant unregister, thread affinity, shutdown. A leak test under the memory-leaks gate. | The same per-update leak, or a use after free, in Lawh's platform layer. |
| B3 | C macros re-typed by hand drift: `SHIM_G_CONNECT_SWAPPED = G_CONNECT_AFTER` (`GtkCHelpers/gtk_helpers.c:17`). | FFI emit: an `extern` constant whose value Bayān states is checked in the generated C with `_Static_assert` against the header's macro. | Silent wrong constants in bindings. |
| B4 | Generated bindings stay honest only with a regenerate-and-diff CI job (`check-generated-gtk-bindings`). | When a binding generator exists (header or GIR to `extern` declarations), its output is checked in and CI regenerates and diffs. Not before a consumer needs it. | Hand-edited generated files. |
| B5 | Missing language features become hacks: fixed-arity builders generated to 2,000+ lines (`Views/TupleView.swift`), `@State` fields found by `memcmp` over struct bytes with a 1500× slower fallback (`State/DynamicKeyPath.swift`). | No action now; when Lawh's API wants either, the answer is a language feature (variadic generics, compile-time field enumeration), not a library trick. | Library code built on memory-layout guesses. |
| B6 | Their manifest sniffs the parent process and environment variables (`Package.swift:25-37, 86-120`), so the dependency graph differs per machine. | Path-deps rule: manifests are declarative; platform and feature selection only through declared conditions and CLI flags. | Builds that differ between editor, CLI and CI. |

## Lawh (asks; Lawh decides)

| # | Lesson | Proposed action |
|---|---|---|
| L1 | Borrow the stack algorithm: probe each child at 0 and ∞ for min and max, flexibility = max − min, distribute by descending priority then ascending flexibility (`Layout/LayoutSystem.swift:245-487`). | Spec 004 reads it; cite the source. |
| L2 | They dropped height-for-width for speed, so `Text` truncates instead of wrapping (`Views/Text.swift:1-56`). | Spec 004 keeps height-for-width, memoised per `(node, constraint)` per frame. |
| L3 | No layout direction anywhere; `leading`/`trailing` map to fixed left/right (`GtkBackend/Features/TextViews.swift:79-87`). | Layout direction is a required input of the 004 layout context; RTL goldens for chrome. |
| L4 | Measurement mutates live widgets during probe passes (`Views/Text.swift:80-84`). | 004 rule and test: measuring is pure; repeated measurement at varying constraints changes no state. |
| L5 | Bottom-up relayout that stops where the size stops changing (`ViewGraph/ViewGraphNode.swift:102-120`). | 004 relayout boundaries, plus a benchmark: one edit in a 500-node tree does O(1) layout work. |
| L6 | 23 optional backend protocols found by runtime casts, with `fatalError` stubs (`Backend/BackendFeatures/BaseStubs.swift`). | One small required platform interface (window, surface, input and IME, clipboard, cursor, scale factor, wakeup); optional extras return a result, never a runtime cast. |
| L7 | Updates coalesced by dropping and sleeping 1.5× the update time (`State/Publisher.swift`). | Invalidation sets dirty bits and asks for one redraw on the OS frame clock; no sleeps. |
| L8 | Programmatic writes fire change handlers and need blocked signals (`Gtk/GObject.swift:37-45`). | Input rule: only OS events fire input handlers; application writes never do. |
| L9 | Real toolkits tested by compilation only. | Keep the golden PNGs; add one real-window smoke test per OS in CI that pumps events under a leak checker. |
| L10 | Self-drawing moves IME and accessibility onto us (swift-cross-ui has neither; native widgets carry them). | A spec slot for the platform text-input protocol (`NSTextInputClient`, TSF, `text-input-v3`/IBus: preedit, caret rect queries, UTF-16 offsets) and for stable semantic node ids, roles and text-range queries for accessibility. |
| L11 | Scale factor and redraw cost are TODOs in every backend. | Plan dirty-rect redraw, glyph and shaping caches and scale-change notifications before 4K full-screen; keep a GPU presentation path open. |

## Midad (asks; Midad decides)

| # | Lesson | Proposed action |
|---|---|---|
| M1 | Native text widgets give IME and BiDi but no control of caret and selection; an editor cannot sit on them. Midad's reason to exist. | Midad owns BiDi caret and selection over Lawh's text-input protocol (L10); edits during IME composition commit or cancel the preedit explicitly. |
| M2 | No key-event or shortcut API in their core. | Raw keys and composed text are two separate input streams. |
| M3 | Polling and sleep-based coalescing add latency. | Midad's input path goes OS event → handler → dirty → frame, with nothing timed in between (depends on B1). |
| M4 | State snapshots across a hot reload (`ViewGraph/ViewGraphSnapshotter.swift`). | Later, if wanted. |

## Not copied

Native widgets in the layout tree; runtime capability casts and `fatalError` stubs; memory-layout reflection;
fixed-arity tuple codegen; sleep-based coalescing and timer polling; compile-only platform CI; dummy fixed-width text
metrics as the only text test (Lawh's shaped golden PNGs are stronger).

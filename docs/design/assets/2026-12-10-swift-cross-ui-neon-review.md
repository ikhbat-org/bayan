**Premise check first:** `swift-cross-ui` is not an architectural peer for Lawh. Most of its code—GIR codegen, 25+ `BackendFeatures` protocols, `GObject` wrappers, `WinUI` projections, Kotlin view shims—exists to bridge native widget toolkits. Lawh is self-drawn, so copying its structure would import complexity you deliberately opted out of. Its value to you is narrower: a clean layout algorithm to borrow, and a clear map of the FFI, event-loop, and platform traps waiting for you once you delete the Swift host.

---

## 1. What `swift-cross-ui` is really betting on (and what fits Lawh)

Their core bet is that **wrapping native widgets buys IME, BiDi, scrolling, and accessibility for free**, while **throwing away every native layout engine** (`GtkFixed`, mutated Auto Layout constraints) lets them own layout in Swift.

* **Native widgets + custom absolute layout — wrong for Lawh (and leaky for them).** Self-drawn is the only viable choice for Midad, because native text widgets are where BiDi caret and selection bugs live and cannot be fixed. Even for `swift-cross-ui`, the hybrid leaks: `Text.computeLayout` has to mutate live GTK widgets during dry runs just to measure them, `GtkFixed` disables GTK's own RTL mirroring, and `swap` breaks z-order.
* **Retained 1:1 view graph with bottom-up relayout — right for Lawh.** `ViewGraphNode.bottomUpUpdate` recomputes a dirty node at its last proposal and stops climbing if its size did not change. Keep this model in Lawh's node table so a cursor blink or single-line edit in Midad never re-lays out the whole window. *What would change my mind:* only if Lawh switches to a pure immediate-mode tree rebuilt every frame, which is a worse fit for a large editor UI.
* **Single-axis proposal layout with `0` / `.infinity` probing and caching — mostly right for Lawh chrome, wrong as-is for wrapped text and the editor canvas.** The `ProposedViewSize` model is clean, but they dropped coupled width-for-height sizing for speed, causing `Text` to truncate instead of wrap cleanly. For Lawh spec 004, **pick** a proposal model that retains height-for-width (`measure(max_width)`) with per-frame memoization, and keep Midad's editor viewport as a dedicated virtualized canvas rather than UI nodes. *What would change my mind:* if Lawh chrome never needs wrapping text in split panes or diagnostic popups (unlikely for Midad).
* **25+ optional capability protocols probed with runtime `as?` casts + `BaseStubs` `fatalError`s — wrong for Lawh.** That makes sense when wrapping six uneven native toolkits, not for a self-drawn renderer. Lawh needs one small, mandatory platform interface (window, surface, input/IME, clipboard, cursor, scale factor, wakeup) with zero `fatalError` stubs.
* **Backend-owned main loop + 50 ms runtime polling — right on loop ownership, wrong on polling.** AppKit and mobile OSes insist on owning the main thread loop; fighting them fails. Bridging the language runtime with a 50 ms timer (`GtkBackend`, `AndroidBackend`) is unacceptable for a code editor.

**Where I disagree with the report's reading:**
* The report treats native widgets as cleanly solving IME and BiDi ("SwiftCrossUI itself never needs IME"; "BiDi correctness is whatever the toolkit gives"). That understates the damage: their `GtkFixed` placement breaks GTK's RTL mirroring, and syncing `TextField` via `setContent`/`getContent` with blocked `changed` signals is fragile during active IME preedit.
* The report flags `DynamicKeyPath`'s `memcmp` byte-scanning as a weak spot, which is true, but misses the lesson: it only exists to imitate SwiftUI's `@State` magic without compiler reflection. Bayān shouldn't imitate `@State` magic at all.
* The report catches the `runInMainThread` leak (`passRetained` + `takeUnretainedValue`), but misses a second GTK lifetime hazard: `SignalBox` passes `Unmanaged.passUnretained`, which risks use-after-free if GTK holds an extra ref on a widget after the Swift wrapper deinits.
* The report treats `DummyBackend`'s fixed-width `2/3 * pointSize` text metrics as an unqualified testing win. For Lawh/Midad, relying on dummy text metrics hides shaping, fallback fonts, and BiDi wrap bugs; your software renderer + golden PNGs is a stronger foundation.

---

## 2. Ten lessons, ranked by value

1. **[Bayān] Never bridge spec 027 fibers to the OS UI loop by polling.**
   * *Action:* Add a **spec 027 requirement**: the fiber reactor must expose a foreign-loop integration hook (wakeup fd / `CFRunLoopSource` / Win32 event + non-blocking `poll_ready()`), plus a test asserting `< 2 ms` wakeup-to-fiber latency.
   * *Cost if skipped:* 50 ms jitter on every async completion (LSP, file I/O, timers) in Midad, just like `swift-cross-ui`'s GTK/Android polling.

2. **[Lawh] Keep layout measurement strictly pure.**
   * *Action:* Add a **spec 004 rule + test**: `measure(node, constraint)` takes read-only `&NodeTable` and never mutates widget, platform, or renderer state; add a test that calls `measure` repeatedly with varying constraints and asserts zero state mutation.
   * *Cost if skipped:* Probing passes corrupt live state (like `swift-cross-ui`'s GTK `Text.computeLayout` dry-run mutation), causing flicker and irreproducible golden PNG diffs.

3. **[Lawh] Put `LayoutDirection` (RTL) and height-for-width into spec 004 now.**
   * *Action:* Make `LayoutDirection (Ltr | Rtl)` a required field of the layout context in **spec 004** so rows, padding, and alignment mirror automatically, and support height-for-width with per-frame `(node_id, constraint)` caching. Add golden tests for RTL chrome and wrapped Arabic/Latin text.
   * *Cost if skipped:* You end up like `swift-cross-ui`—`leading`/`trailing` hardcoded to left/right and wrapped text truncating—forcing a painful rewrite across every container.

4. **[Bayān] Enforce callback lifetimes in the handler table and verify C constants at compile time.**
   * *Action:* Add a **spec 023 rule + test suite**: C callbacks only ever pass generational typed handles, with a mandatory `destroy_notify` path for cancellable C registrations, tested under ASAN/LSAN for drop-before-fire and fire-after-unregister. Emit `_Static_assert` checks in generated C for any wrapped C macro constants instead of hand-written shims.
   * *Cost if skipped:* Per-update memory leaks (like `GtkBackend`'s `runInMainThread`) and silent macro typos (like `SHIM_G_CONNECT_SWAPPED = G_CONNECT_AFTER`).

5. **[Lawh] Pair headless deterministic tests with real-OS CI smoke tests.**
   * *Action:* **CI rule**: keep golden PNGs for visual/text correctness, add a fast headless harness for layout/event unit tests, AND run at least one real-window smoke test per OS in CI (`xvfb-run` on Linux, offscreen window on macOS) pumping 100 events with ASAN/LSAN enabled.
   * *Cost if skipped:* Compile-only platform CI (as `swift-cross-ui` does for AppKit, GTK4, WinUI, UIKit, Android) lets FFI leaks and launch crashes ship unnoticed.

6. **[Lawh] Implement relayout boundaries (bottom-up dirtying with size-change cutoff).**
   * *Action:* Add a **spec 004 rule + benchmark**: dirty nodes recompute at their cached constraint and stop propagating upward when their box is unchanged. Benchmark typing in a 1-node editor inside a 500-node chrome tree asserting $O(1)$ layout work.
   * *Cost if skipped:* Every keystroke or caret blink in Midad triggers a full-window layout pass.

7. **[Midad / Lawh] Never emit user-input callbacks from programmatic state updates.**
   * *Action:* **Lawh input rule**: state writes from application code never fire `on_change` handlers; input events originate only from OS event dispatch. Document updates in Midad during active IME composition must explicitly commit or cancel the preedit range.
   * *Cost if skipped:* Update feedback loops, `blockableSignalNames`-style hacks, cursor jumps, and corrupted IME composition.

8. **[Lawh] Keep the platform FFI surface small, mandatory, and free of `fatalError` stubs.**
   * *Action:* **Platform FFI spec rule**: define one minimal `PlatformHost` trait that every OS implements completely; optional OS extras (native file dialogs, system menu bar) return explicit `Option`/`Result`, never runtime casts or panicking stubs.
   * *Cost if skipped:* Platform drift and silent feature breakage across OSes (like `swift-cross-ui`'s `BaseStubs` and broken `Picker.inspect` across four backends).

9. **[Bayān] Keep package manifests pure and environment-independent.**
   * *Action:* **Bayān package manager rule** (for path dependencies in flight): forbid env-var sniffing or parent-process inspection in manifests; express platform/feature selection strictly via declarative target conditions and explicit CLI flags.
   * *Cost if skipped:* Non-reproducible dependency graphs across IDE/CLI/CI, like `swift-cross-ui`'s `Package.swift`.

10. **[Lawh] Coalesce invalidations to the OS frame clock, never with sleep timers.**
    * *Action:* **Lawh render-loop rule**: state mutations only set dirty bits and schedule one next-frame redraw (`CVDisplayLink` / GTK frame clock / `WM_PAINT`). Ban `sleep()` for UI backpressure.
    * *Cost if skipped:* Either main-thread starvation during bursty LSP/scroll events or artificial latency like `swift-cross-ui`'s `1.5x` sleep throttler.

---

## 3. What to take directly vs. what not to copy

**Take directly:**
* **1D stack distribution algorithm** (`LayoutSystem.swift:245-487`): probing min (`0`) and max (`.infinity`), computing flexibility (`max - min`), and distributing space by descending priority then ascending flexibility. Add height-for-width and RTL mirroring on top.
* **Bottom-up relayout with size-change cutoff** (`ViewGraphNode.bottomUpUpdate`).
* **Dedicated layout performance benchmark** (`Benchmarks/LayoutPerformanceBenchmark`) with an optional visual runner to catch quadratic regressions early.
* **CI regeneration-diff check** (`check-generated-gtk-bindings`) for any generated FFI bindings or compiled style tables.
* **Tiny C shims only where C macros/types cannot cross FFI directly** (`GtkCHelpers`), upgraded with `_Static_assert` verification.

**Explicitly do NOT copy:**
* **Mixing native widgets into the layout tree.** Don't pull in a native text field or scroll view as a shortcut; the only native UI Lawh should ever call are top-level OS modals (file open/save) and the macOS menu bar. *What would change my mind:* only if you decide to ship a native WebView, which Midad does not need.
* **Memory-layout reflection (`DynamicKeyPath` `memcmp` + `Mirror` fallback).** Use explicit handles and state structs in Bayān.
* **GYB fixed-arity tuple codegen (`TupleView` 2,125 lines).** Lawh already has a node table—children are slices/ranges of node IDs.
* **Sleep-based coalescing (`1.5x` duration) and 50 ms run-loop polling.**
* **Runtime capability casts (`as? BackendFeatures.X`) and `fatalError` stub protocols.**
* **Compile-only CI for platform backends**.

---

## 4. Lifetime rules for Bayān's typed-index handler table

Passing a typed index to C prevents raw pointer use-after-free, but it does not solve ABA, re-entrancy, cross-thread dispatch, or teardown. Here is what I would pick for each rule and what would change my mind:

1. **Stale index after unregister (ABA):**
   * **Pick:** Pack a **generational index** into the `usize` passed as `user_data` (on 64-bit: 32-bit slot + 32-bit monotonic generation; reserve generation `0` as invalid). On lookup, mismatching generation = stale.
   * *What would change my mind:* 32-bit targets with high churn where a 16-bit generation could wrap; there, pass a 64-bit handle via a small pinned slot or widen the handle type where C allows.

2. **C callback arriving after free / unregister:**
   * **Pick:** **Safe no-op returning a per-signature default sentinel** (e.g., `0` / `G_SOURCE_REMOVE`) in release builds, plus an optional debug log. Never abort in release—async C APIs legitimately race with unregister. For one-shot or cancellable registrations (like `g_idle_add_full`), also provide an idempotent `destroy_notify` trampoline that unregisters and drops the `Owned<dyn I>` if C cancels without firing.
   * *What would change my mind:* Synchronous, non-cancellable C callbacks in test builds—add a test-mode flag that fails on unexpected stale dispatch.

3. **Unregister from inside the callback (re-entrancy):**
   * **Pick:** **Move (`take`) the `Owned<dyn I>` out of the slot before calling it**, leaving the slot marked `InFlight(gen)` and the table unlocked so the callback can freely register new handlers (growing/reallocating the table) or call `unregister(self_handle)`. If `unregister` is called while `InFlight`, flip the slot to `Tombstone` and bump its generation immediately; when the callback returns, `Tombstone` drops the handler and frees the slot, otherwise put it back.
   * *What would change my mind:* OS callbacks that re-enter the *same* handler synchronously (e.g., a modal dialog or live window resize loop nested inside an event handler). If Lawh needs same-handle re-entrancy, either forbid `&mut self` on re-entrant callbacks (dispatch `&self` with interior state) or explicitly trap on same-handle re-entrancy. Decide this before implementing macOS window resize callbacks.

4. **Callbacks from foreign threads:**
   * **Pick:** **Two explicit registration modes enforced at registration:**
     * *Main-thread / thread-affine (default for Lawh):* stores owning `ThreadId`. Trampoline checks `current_thread == owner_thread` and **hard-traps** on mismatch so wrong-thread C callbacks never silently corrupt UI state.
     * *Foreign-thread (`Send`/`Sync`):* stored in a mutex-guarded global table. Trampoline assumes **no Bayān fiber context**—it runs on the raw OS stack and only enqueues a message + pokes the spec 027 wakeup handle.
   * *What would change my mind:* If Bayān lacks `Send`/`Sync` traits in spec 023, enforce it via a runtime `thread_affine: bool` flag at registration and keep the table mutex-guarded.

5. **Process exit (teardown order):**
   * **Pick:** **Explicit drain on shutdown + static `ShuttingDown` tombstone.** Stop the C event loop (or hook `applicationWillTerminate` on macOS, where `NSApplication.terminate` calls `exit()` without unwinding `main()`), atomically flip the table state to `ShuttingDown`, and drain/drop every remaining `Owned<dyn I>` so files flush and LSAN sees zero leaks. Never free the table's top-level state header itself, so any late `atexit` or rogue background C callback safely reads `ShuttingDown` and returns the no-op sentinel.
   * *What would change my mind:* Nothing—freeing global callback tables during `exit()` while C frameworks are still tearing down is a classic source of shutdown crashes.

---

## 5. Unplanned risks for Lawh / Midad, ranked by risk

1. **IME and OS Text Input Protocol (Highest risk — existential for Midad).**
   `swift-cross-ui` has zero IME code because native widgets handle it. Deleting your Swift host leaves Lawh/Midad with none. Arabic/Hebrew diacritics, layout switching, dead keys, and CJK composition require implementing `NSTextInputClient` (macOS), TSF (Windows), and `zwp_text_input_v3` / `GtkIMContext` (Linux). The hard part isn't just receiving preedit strings—the OS synchronously queries your editor mid-keystroke for the screen rect of the caret/marked range (to place candidate windows) and uses UTF-16 offsets on macOS/Windows. Plan this as a core Lawh platform protocol, not a Midad afterthought.

2. **Event-Loop Integration (Spec 027 fibers vs. OS main loop).**
   `swift-cross-ui`'s 50 ms polling hack shows what happens when a runtime loop and a UI loop don't share a wakeup mechanism. If spec 027 assumes it owns `kqueue`/`epoll`, you will either block UI events, poll with 50 ms jitter, or push UI work off the main thread (which breaks synchronous OS callbacks like `NSTextInputClient` and live resize). Spec 027 needs an external-loop integration mode from the start.

3. **End-to-End Latency (Software renderer + DPI + BiDi shaping).**
   `swift-cross-ui` needed sleep-based throttling on GTK3 and had to drop 2D layout negotiation for speed. **Premise warning:** Lawh's software renderer is great for golden PNG tests, but unclipped full-frame software rasterization at Retina/4K (`2x`–`3x` scale—which `swift-cross-ui` also left as TODOs across GTK, UIKit, and WinUI) plus BiDi + shaping on every keystroke will miss 16 ms / 8 ms frame budgets. Plan dirty-rect partial redraws, glyph/line-shaping caches, and scale-factor change notifications now—or plan a GPU presentation path before Midad scales to full-screen 4K.

4. **RTL UI Chrome (Beyond the editor buffer).**
   Even a multi-year framework like `swift-cross-ui` never built RTL layout. Midad's buffer BiDi is your differentiator, but Arabic/Hebrew users also expect mirrored tabs, file trees, scrollbars, gutters, and mixed-direction status bars. If Lawh spec 004 ships LTR-only, you will bake LTR assumptions into every widget.

5. **Accessibility (Screen readers and OS automation).**
   `swift-cross-ui` has no cross-platform a11y API and rides on native widget defaults. A self-drawn canvas is invisible to VoiceOver, UI Automation, and AT-SPI. Ranked #5 only because it doesn't block an early Midad alpha, *but* retrofitting it later is expensive if Lawh's node table doesn't reserve stable semantic IDs, roles, and text-range query hooks (or a bridge to AccessKit) early.

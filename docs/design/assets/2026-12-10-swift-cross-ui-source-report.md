# swift-cross-ui: source report

Clone: `/Users/sy/Developer/ikhbat.org/bayan/tmp/research/swift-cross-ui`. HEAD `c5f51e5` (2026-12-10, "GtkCodeGen: Allow signals handlers to return things (#816)"). All paths below are relative to the clone root.

Coverage note. I read the core (view graph, layout, state, backend protocols, scenes, App entry), the GTK4 binding layer and GtkBackend, the code generator, AppKit/UIKit/WinUI/Android entry points and their Core/windowing code, the tests, CI and docs. I did not read every file of the four non-GTK backends (AppKitBackend about 4.2k lines, WinUIBackend.swift 2.7k lines, AndroidBackend and its Kotlin). Claims about those backends are limited to what I opened or grepped.

## 1. What the project is attempting

**Goal.** A SwiftUI-like framework in Swift (5.10+) that renders through native toolkits: `README.md:11` ("A SwiftUI-like framework for creating cross-platform apps in Swift (5.10+)"). Users write `App`/`Scene`/`View` with `@State`, and a backend maps views onto native widgets. A sample app is at `README.md:49-80`.

**Explicit non-goal.** Exact SwiftUI API parity: `README.md:13-14` ("does not attempt to replicate SwiftUI's API perfectly"). Parity gaps are tracked by tooling instead: `APITool/` diffs the public API against SwiftUI's swiftinterface files (macOS host only, `APITool/README.md`) and generates stubs in `Sources/_SwiftCrossUIPortingKit/Generated/Enums.swift`. `Scripts/analyze_api.sh` and `Scripts/generate_porting_kit.sh` run both, and CI runs them (`.github/workflows/build-test-and-docs.yml`, job `apitool`).

**Supported backends** (`README.md:118-124`, `Package.swift:132-148`):

| Backend | Toolkit | Status in README |
|---|---|---|
| AppKitBackend | AppKit | "Supports all SwiftCrossUI features" |
| UIKitBackend | UIKit (iOS, tvOS, Catalyst, visionOS per `Package.swift:57`) | "most features" |
| AndroidBackend | Android Views | "most features"; built only on Swift >= 6.2 and not under xcodebuild (`Package.swift:44-52`) |
| WinUIBackend | WinUI 3 / Windows App SDK | "most features" |
| GtkBackend | GTK 4 | Linux, macOS, Windows; "most features" |
| Gtk3Backend | GTK 3 | for older distros; "Quite buggy on macOS" |
| DefaultBackend | picks one of the above per OS | `Sources/DefaultBackend/DefaultBackend.swift`, `Package.swift:54-83`, override with `SCUI_DEFAULT_BACKEND` |

**Dead or disabled backends.** `CursesBackend` (147 lines, uses TermKit, still declares `AppBackend`, which is now a deprecated alias), `QtBackend` (198 lines, uses Qlift) and `LVGLBackend` (199 lines) exist under `Sources/` but are commented out of `Package.swift:117-119, 164-165, 354-369`. Their own TODOs (`CursesBackend.swift:64,78,96,114`, `QtBackend.swift:9-10,51,122`, `LVGLBackend.swift:169`) show they are stubs. No Qt backend is built.

**Maturity.** Pre-1.0. The README tells users to depend on `.upToNextMinor(from: "0.2.0")` (`README.md:53`). `README.md:25` says "still a work-in-progress; proper documentation and tutorials are on the horizon". Docs have `TODO` stubs (`SwiftCrossUI.docc/Implementation details.md:24`, `SwiftCrossUI.docc/SwiftCrossUI.md:24`). `State.swift:4` has `// TODO: Document State properly, this is an important type.`

**Licence.** MIT, "Copyright (c) 2022 stackotter" (`LICENSE`). The generated GTK wrapper directories carry their own `LICENSE.md` (`Sources/Gtk/LICENSE.md`, `Sources/Gtk3/LICENSE.md`, excluded in `Package.swift:196`, `:225`). `Sources/Gtk/Application.swift:2` still has a "Copyright 2015 Tomas Linhart" header, so the GTK layer descends from a third-party wrapper. I did not read `LICENSE.md` to confirm its terms.

**Activity.** The clone is shallow (`.git/shallow` exists, one commit), so no history is available. What I can see: the head commit is dated 2026-12-10 and references PR #816; issue/PR numbers cited in code reach at least #728 (`Views/HorizontalControlSpacer.swift:8`). GitHub org is moreSwift (`README.md` badges, `Package.swift` dependencies), with `stackotter` as the principal author (about 40 `TODO(stackotter)` markers) and `bbrk24` and `kaascevich` as other named contributors. `CODEOWNERS` exists (not read). Governance files: `LLM_POLICY.md` (disclosure and understanding rules for AI-assisted PRs), `.github/workflows/reject-ai-co-authors.yml`, `CODE_OF_CONDUCT.md`, `CONTRIBUTING.md`. Funding via OpenCollective (`README.md:23`). Community is on Discord (`README.md:19`). Docs are DocC, published to GitHub Pages (`build-test-and-docs.yml` jobs `assemble-docs`, `deploy-docs`). Version tags and release history: not found (shallow clone).

## 2. Architecture

### 2.1 Modules (`Package.swift`)

Tools version 5.10 (`Package.swift:1`), platforms macOS 12, iOS 15, tvOS 15, visionOS 1 (`:122`).

| Target | Role |
|---|---|
| `SwiftCrossUI` | Core: views, scenes, state, layout, environment, backend protocols (`Package.swift:166-188`). Builds with `StrictConcurrency`. |
| `SwiftCrossUIMacrosPlugin` | SwiftSyntax macros: `@Entry` (`EntryMacro.swift`), `@ObservableObject` (`Observability/ObservableObjectMacro.swift`), backend cast macro (`CastBackendMacro.swift`), hot reloading macros (`HotReloading/`). |
| `SwiftCrossUIMetadataSupport` | Metadata support for the Swift Bundler metadata injection (see `App.swift:163-223`, which parses a binary metadata blob). |
| `_SwiftCrossUIPortingKit` | Generated SwiftUI-API stubs to ease porting (`Generated/Enums.swift`, `Extensions.swift`, `Structs.swift`). |
| `AppKitBackend`, `UIKitBackend`, `WinUIBackend`, `AndroidBackend`, `GtkBackend`, `Gtk3Backend` | Backends. |
| `Gtk`, `Gtk3` | Swift wrappers over GTK 4 / GTK 3, mostly generated. |
| `CGtk`, `CGtk3` | `systemLibrary` targets (modulemap plus umbrella header). |
| `GtkCHelpers`, `Gtk3CHelpers` | Small C shims. |
| `GtkCodeGen` | Executable: GIR XML to Swift generator. |
| `WinUIInterop` | C++ shim (`dummy.cpp` is 6 lines; its only job is to make `ShObjIdl.h`/`Windows.h` importable). |
| `AndroidBackendShim` | C shim (`impl.c`, `android_log`). |
| `DummyBackend` | In-memory backend for tests and benchmarks. |
| `DefaultBackend` | Re-exports the right backend. |
| `LayoutPerformanceBenchmark` | Benchmark executable (`Benchmarks/`). |

External dependencies: XMLCoder (GIR parsing), swift-syntax 601-603, swift-macro-toolkit, swift-image-formats, swift-winui (moreSwift), swift-mutex, swift-collections, swift-observation-polyfill (moreSwift), swift-log, AndroidKit and swift-java (stackotter fork), swift-docc-plugin (`Package.swift:124-165, 387-401`).

The templated sources use `gyb` (`gyb/gyb.py`, `Scripts/generate_gyb.sh`) to produce the `TupleView`, `ViewBuilder`, `SceneBuilder`, `TableRowBuilder` and `TupleScene` families. Examples: `Views/TupleView.swift` is 2125 lines, `Scenes/TupleScene.swift` is 2225. The `.gyb` files are excluded from the target (`Package.swift:176-182`). Result type: arities are fixed at generation time, not variadic generics.

### 2.2 Backend abstraction

Backends are protocols grouped under the namespace `enum BackendFeatures` (`Sources/SwiftCrossUI/Backend/BackendFeatures.swift`). Three compositions matter:

- `BaseAppBackend = Core & Containers & PassiveViews & Controls` (`Backend/BaseAppBackend.swift:13-17`). This is the minimum for a backend to be usable; the view graph is generic over it (`ViewGraphNode<NodeView, Backend: BaseAppBackend>`, `ViewGraph/ViewGraphNode.swift:9`).
- `FullAppBackend` adds the optional feature protocols (`Backend/FullAppBackend.swift`): MenuButtons, Paths, Alerts, Sheets, IncomingURLs, ExternalURLs, RevealFiles, ApplicationMenus, FileDialogs, CornerRadius, WebViews, Tables, Gestures, Tooltips, Colors, DatePickers, Windowing, Gradients, FocusHandling, FocusDisabling, ColorPickers, Icons, ViewOpacity. `AppBackend` is a deprecated alias for it (`FullAppBackend.swift:~60`, refers to PR #513).
- `BaseStubs` supplies `fatalError` defaults for every requirement so a new backend can compile incrementally (`Backend/BackendFeatures/BaseStubs.swift:1-594`, doc at `:1-50`). It is deprecated in release builds (`:46-53`).

Optional features are discovered at runtime with `as? any BackendFeatures.X` casts, for example `ViewGraph.swift:42-43` (IncomingURLs), `_App.swift:29,92` (ApplicationMenus). So a view that needs a missing feature must degrade or crash by itself; the type system does not stop it.

Design rules are stated in `BackendFeatures.swift:55-86`: children of a widget cannot be mutated after creation except through the container API ("nest another container"); control value-setting is separate from property updating; `create*` takes only parameters that have no sensible default.

**`Core` requirements** (all `@MainActor`; `Backend/BackendFeatures/Core/`):

- Lifecycle, `Core.swift`: `init()`, `deviceClass` `:23`, `static earlySetup()` `:34`, `runMainLoop(_ callback)` `:63`, `nonisolated runInMainThread(action:)` `:75`, `computeRootEnvironment` `:84`, `setRootEnvironmentChangeHandler` `:93`.
- Widget basics, `Widgets.swift`: `associatedtype Widget` `:7`, `defaultPaddingAmount` `:11`, `show(widget:)` `:21`, `showUpdate(of:)` `:33`, `tag(widget:as:)` `:46`, `naturalSize(of:)` `:55`, `setSize(of:to:)` `:71`.
- Containers, `GenericContainers.swift`: `createContainer` `:10`, `removeAllChildren` `:15`, `insert(_:into:at:)` `:23`, `swap(childAt:withChildAt:in:)` `:33`, `setPosition(ofChildAt:in:to:)` `:41`, `remove(childAt:from:)` `:48`. There is no auto-layout vocabulary: the backend only places children at absolute integer positions that SwiftCrossUI computed.
- Windowing, `CoreWindowing.swift`: `associatedtype Window` `:7`, `supportsMultipleWindows` `:11`, `canOverrideWindowColorScheme` `:18`, `restoresWindowFrames` `:29`, `createWindow(withDefaultSize:id:)` `:47`, `updateWindow` `:55`, `setTitle` `:62`, `setChild(ofWindow:to:)` `:71`, `size(ofWindow:)` `:77`, `isWindowProgrammaticallyResizable` `:86`, `setSize(ofWindow:to:)` `:93`, `setSizeLimits` `:105`, `setResizeHandler` `:118`, `show(window:)` `:130`, `activate(window:)` `:138`, `computeWindowEnvironment` `:148`, `setWindowEnvironmentChangeHandler` `:168`.

**`Containers`** (`Containers/`): ScrollContainers (`scrollBarWidth` `:19`, `createScrollContainer` `:25`, `updateScrollContainer` `:44`); SelectableListViews (create `:10`, update `:14`, `baseItemPadding` `:28`, `minimumRowSize` `:38`, `setItems` `:56`, `setSelectionHandler` `:67`, `setSelectedItem` `:77`); SplitViews (`createSplitView` `:16`, `setResizeHandler` `:24`, `sidebarWidth` `:33`, `setSidebarWidthBounds` `:41`, `visibleColumns` `:50`, `showColumn` `:56`, `internalPadding` `:69`, `setColumnVisibilityChangeHandler` `:84`).

**`PassiveViews`**: Images (`requiresImageUpdateOnScaleFactorChange` `:15`, `createImageView` `:22`, `updateImageView` `:46`); TextViews (`resolveTextStyle` `:21`, `size(of:whenDisplayedIn:proposedWidth:proposedHeight:environment:)` `:49`, `createTextView` `:66`, `updateTextView` `:74`).

**`Controls`**: Buttons (`createSimpleButton`/`updateSimpleButton` `:14,24`, `createButton(wrapping:)`/`updateButton` `:45,54`, `buttonPadding` `:69`, `defaultButtonStyle` `:74`, `computeButtonLabelEnvironment` `:82`); Checkboxes, Switches, ToggleButtons (create, update, `setState`); Pickers (`supportedPickerStyles` `:8`, `defaultPickerStyle` `:11`, `createPicker(style:)` `:20`, `updatePicker` `:35`, `setSelectedOption` `:48`); ProgressBars `:11,21`; ProgressSpinners `:11,18`; SecureFields, TextFields (create `:13`, update `:26`, `setContent` `:39`, `getContent` `:45`); Sliders (`:9,22,36`); TextEditors (`:12,26,37,43`).

**Optional protocols** (`Backend/BackendFeatures/*.swift`): Menus (`MenuButtons` `:9` with `menuImplementationStyle` `:22`, `createPopoverMenu` `:30`, `updatePopoverMenu` `:38`; sub-protocols `AttachedMenus` `:48` and `PopoverMenus` `:69`); Alerts (`createAlert` `:19`, `updateAlert` `:30`, `showAlert` `:53`, `dismissAlert` `:67`); Sheets (`createSheet` `:18`, `updateSheet` `:54`, `presentSheet` `:81`, `dismissSheet` `:96`, `size(ofSheet:)` `:102`); WindowBehaviors `:13` and WindowClosing `:33` (`Windowing.swift`); Tables (`createTable` `:22`, `setRowCount` `:31`, `setColumnLabels` `:40`, `setCells` `:56`); Paths (`createPathWidget` `:13`, `createPath` `:22`, `updatePath` `:39`, `renderPath` `:56`); FocusHandling (`registerFocusObservers` `:16`, `setFocusEffectDisabled` `:24`, `setFocus` `:27`) and FocusDisabling `:34`; Tooltips `:14,22`; WebViews `:12,21,32`; Colors (`createColorableRectangle` `:10`, `setColor` `:17`, `resolveAdaptiveColor` `:27`); CornerRadius `:14,22`; DatePickers `:14,16`; ColorPickers `:10,22,30`; Icons `:14,22`; IncomingURLs `:13`; ExternalURLs `:13`; RevealFiles `:15`; ApplicationMenus `:16`; ViewOpacity `:4`; FileDialogs (`showOpenDialog` `FileOpenDialogs.swift:21`, `showSaveDialog` `FileSaveDialogs.swift:20`); Gestures (HoverGestures `:14,25`, TapGestures `:16,30`); Gradients (Linear/Radial/Angular create and update, `:8,16` each).

Contributor guidance for adding methods: `SwiftCrossUI.docc/Adding new backend methods.md`, `SwiftCrossUI.docc/Custom backends.md` (names only, not read in detail).

### 2.3 View, state and update model

**There is no virtual tree diff.** The view graph is a retained tree of `ViewGraphNode` objects, one per view, each owning exactly one backend widget for its whole lifetime (`ViewGraphNode.swift:9-18`, `View.swift:55-67` doc comment: "A view is represented by the same widget instance for the whole time that it's visible"). A view that wants to swap content uses a container widget and inserts or removes child widgets.

The `View` protocol (`Views/View.swift`) has the user-facing `body` and, below it, the internals a view can override: `children(backend:snapshots:environment:)` `:23`, `layoutableChildren` `:35`, `asWidget` `:50`, `computeLayout` `:72`, `commit` `:88`. The default implementations forward to `body` (`:121-210`) and, for `asWidget`, wrap the body in a `VStack` (`:171-176`). Built-ins use `TypeSafeView` (`Views/TypeSafeView.swift`, adds an associated `Children` type and force-casts the erased children) or `ElementaryView` (leaf views). `Text` is a leaf (`Views/Text.swift:67-133`).

**Per-node update, two phases** (`ViewGraphNode.swift`, docs in `SwiftCrossUI.docc/Implementation details.md`, section "View updates"):

1. `computeLayout(with:proposedSize:environment:)` `:136-232`. It may be called many times with different proposals. It re-evaluates the view (swapping in `newView` and carrying state over via `dynamicPropertyUpdater.update`, `:182-184`), runs `view.computeLayout` inside `observe(with:)` so Observation accesses are tracked (`:186-196`), and stores the result in `resultCache` keyed by `ProposedViewSize` (`:200`). Two shortcuts: return `currentLayout` if the proposal equals the last one and the cache is non-empty (`:154-163`); return `resultCache[proposal]` when `environment.allowLayoutCaching` is set, i.e. in a probing pass (`:164-168`).
2. `commit()` `:234-309`. It applies focus properties, warns if the layout was computed with caching on or has an infinite dimension, calls `view.commit` (which sets widget sizes and positions), clears `resultCache` and calls `backend.showUpdate(of:)`.

**Bottom-up updates.** A state change calls `bottomUpUpdate()` (`:102-120`). The node recomputes its layout using `lastProposedSize`. If the size is unchanged it commits alone. If the size changed it caches the result and calls `parentEnvironment.onResize`, which re-enters `bottomUpUpdate` on the parent. So the update climbs only as far as the size change does.

**Children containers.** `ViewGraphNodeChildren` (`ViewGraph/ViewGraphNodeChildren.swift`) is implemented per view kind: `TupleViewChildrenN` (generated), `ForEachViewChildren`, `EitherView`, `OptionalView`. `ForEach` does keyed reconciliation by identifier: reuses nodes whose ID persists, swaps widgets into position, creates nodes for new IDs and queues `insertChild`/`swapChildren`/remove changes that are applied to the backend during commit (`Views/ForEach.swift:73-180, 215-352`). It warns on duplicate IDs (`:120`). Unused widgets are not recycled (`ForEach.swift:178` TODO).

**State.**
- `@State` (`State/State.swift`, `State/StateImpl.swift`): a box holding a reference-type storage object, so `Binding`s survive view re-creation (`StateImpl.swift:1-16`). Each assignment calls `storage.postSet()`, which fires a `Publisher`. If the value is an `ObservableObject`, its `didChange` is linked upstream (`StateImpl.swift:20-34`).
- Observation: two systems coexist. (a) SwiftCrossUI's own `ObservableObject` + `@Published` + `Publisher` (`State/ObservableObject.swift`, `Published.swift`, `Publisher.swift`), with an `@ObservableObject` macro. Only `@Published` properties publish (`ObservableObject.swift:1-40` doc). (b) Swift Observation via the polyfill: `ModelObserver.observe(with:_:)` wraps every `body`/layout computation in `withObservationTracking` and dispatches `viewModelDidChange` via `backend.runInMainThread`, ignoring stale observation IDs (`State/ModelObserver.swift:48-68`). `State/Observation.swift:1-3` re-exports ObservationPolyfill on Apple platforms only.
- A view's `@State` properties are found, not declared. `DynamicPropertyUpdater` (`State/DynamicPropertyUpdater.swift`) computes the byte offset of each `DynamicProperty` field once per type and caches it (`:1-45`). `DynamicKeyPath` finds an offset by `memcmp`-matching the property's bytes inside the struct (`State/DynamicKeyPath.swift:11-60`); if zero or multiple matches are found it logs a warning and returns nil, and the code falls back to `Mirror`, documented as up to 1500x slower (`Implementation details.md` "Fallback method"). This is memory-layout reflection, not a public Swift API, and it depends on `forEachField(of:)` (`ForEachField.swift`).
- Subscriptions: `ViewGraphNode.init` registers `value.didChange.observeAsUIUpdater(backend:)` for every `ObservableProperty` field of a view (`ViewGraphNode.swift:96-122`). `observeAsUIUpdater` (`Publisher.swift:~85-160`) coalesces: at most one queued update per publisher, extras are dropped ("merged"), and the serial queue then sleeps for 1.5x the smoothed update length when merging is frequent. It exists to stop main-thread starvation on slow Gtk3 machines (doc comment, `Publisher.swift:~75-100`).
- `@Environment`, `@AppStorage` (`State/AppStorage/`, `Mutex`-guarded cache, TODO at `AppStorage.swift:11` about external changes), `@FocusState` (`State/FocusState.swift`), `Binding`, `Bindable`.

**Preferences** propagate upward in `ViewLayoutResult.preferences` (`ViewGraph/PreferenceValues.swift`, `Layout/ViewLayoutResult.swift:20-45`); used for `onOpenURL`, layout priority, commands, etc.

**Hot reloading / snapshots.** `ViewGraphSnapshotter` serialises `SnapshottableProperty` state as JSON per node (`ViewGraph/ViewGraphSnapshotter.swift`); `HotReloadableView` restores it after a dylib swap. Compiled in only with `SCUI_HOT_RELOADING=1` and a dynamic library type (`Package.swift:86-91, 99-120`). Some views do not snapshot: `Views/List.swift:145`, `Views/Table.swift:33`, `Views/ScrollView.swift:27` (unverified).

**Scene layer.** `App.main()` (`App.swift:148`) constructs `_App` (`_App.swift`), a `ModelObserver` that calls `backend.runMainLoop` and, in the callback, computes the root environment, builds the scene graph, installs a root-environment change handler and updates the graph (`_App.swift:52-110`). Scenes: `WindowGroup`, `Window`, `AlertScene`, `Commands`/`CommandMenu` (`Scenes/`). `WindowReference` ties a window to a `ViewGraph` and handles resizing; it runs a probing layout at proposal `.zero` with caching to get the minimum window size (`Scenes/WindowReference.swift:~170-200`).

### 2.4 Layout algorithm

SwiftCrossUI does all layout itself and gives backends only integer sizes and positions. `LayoutSystem` (`Layout/LayoutSystem.swift`, 718 lines) follows SwiftUI's proposal model:

- `ProposedViewSize` has optional width/height; `nil` is "unspecified/ideal", `0` is "minimum", `.infinity` is "maximum" (`Layout/ProposedViewSize.swift:1-20`). `ViewSize` is `Double`-based (`Layout/ViewSize.swift`). `roundSize` rounds up and clamps (`LayoutSystem.swift:10-22`).
- Stacks, `computeStackLayout` `:110-225`: if the stack-axis proposal is 0, infinite, nil or there is at most one child, it lays children out in sequence with the same proposal (fast path, `:130-196`). Otherwise `recomputeCache` (`:245-335`) probes every child at proposal 0 and at infinity along the stack axis (with `allowLayoutCaching` on) to get minimum and maximum length, defines flexibility as max minus min, sorts by descending layout priority then ascending flexibility (the objc.io "HStack ordering" article is cited at `:252`), and groups children by priority into `LayoutPriorityGroup`s. `computeLayouts` (`:411-487`) then distributes space per group. `commitStackLayout` (`:336-410`) places children; when the perpendicular proposal is nil it redistributes space on commit (`shouldRedistributeSpaceOnCommit`, `:227-242`).
- ZStack has a parallel path (`computeZStackLayout` `:488`, `recomputeZStackCache` `:570`, `commitZStackLayout` `:682`). `environment.usesZStackLayout` switches a stack to it (`:119`).
- Hidden/empty children are excluded from spacing via `ViewSize.participateInStackLayoutsWhenEmpty` (`ViewLayoutResult.swift:5-9`, marked "will be removed once we properly support dynamic alignment and spacing").
- Other modifiers live in `Views/Modifiers/Layout/`: Frame (357 lines), Padding, Overlay, Background, AspectRatio, FixedSize, LayoutPriority. `GeometryReader` and `ScrollView` exist.
- Design trade-off, documented in `Views/Text.swift:1-56`: the old layout system had separate "minimum width for current height" and "minimum height for current width"; it was dropped for performance. As a result `Text` truncates to its proposal instead of wrapping to a minimum width, and wrapping needs a `ScrollView` or `fixedSize`. `SwiftCrossUI.docc/Layout performance.md` and `Benchmarks/LayoutPerformanceBenchmark` cover the performance work.
- Open item in the core algorithm: `LayoutSystem.swift:169` ("How does SwiftUI handle space reservation during relayouts?").

### 2.5 Environment

`EnvironmentValues` (`Environment/EnvironmentValues.swift`, 525 lines) is a value type: `values: [ObjectIdentifier: Any]` plus a separate map for `ObservableObject`s (`:~30-55`). Keys are declared with `EnvironmentKey` or the `@Entry` macro. It carries the backend reference (used for font resolution, `:5-20`), `onResize`, `allowLayoutCaching` and `window`. Modifiers change it by passing a modified copy to children in `computeLayout` (`Implementation details.md` "Environment"). A missing observable object triggers `fatalError` (`EnvironmentValues.swift:~48`). `@Environment` is a `DynamicProperty` refreshed on every update (`_App.swift:37` TODO asks whether that is needed on state changes).

### 2.6 Animation

Not found. `grep` for `withAnimation`, `.animation(` and `transition` in `Sources/SwiftCrossUI` returns no animation API (matches for "animation" are in ProgressBar and similar doc text). Backends commit layout directly with no interpolation hook in `BackendFeatures`.

### 2.7 Text and input

What exists:
- `Text` is a `String` (`Views/Text.swift:57-62`). I found no `AttributedString`, no `LocalizedStringKey`, no `Locale`-aware text type, and no `NSLocalizedString`/`String(localized:)` use in `SwiftCrossUI` or `AppKitBackend` (grep returned nothing). Rich text is not found.
- Styling: `Font` (`Values/Font.swift`), `TextStyle` (349 lines), `TextCase`, `LineLimit`, `multilineTextAlignment` (`.leading/.center/.trailing`), `isTextSelectionEnabled`, `TextContentType` (`Values/TextContentType.swift`, applied in AppKit, UIKit and WinUI text fields per grep). Text transforms are applied in the core before measuring (`Text.swift:76`).
- Measurement is delegated to the backend per call: `TextViews.size(of:whenDisplayedIn:proposedWidth:proposedHeight:environment:)` (`PassiveViews/TextViews.swift:49`). AppKit uses `NSString.boundingRect` with `.truncatesLastVisibleLine` (`AppKitBackend/Features/TextViews.swift:5-37`). GTK uses Pango on the actual label widget (`GtkBackend/Features/TextViews.swift:5-58`, `Gtk/Utility/Pango.swift`). DummyBackend uses a fixed-width character model (`DummyBackend/Features/TextViews.swift:20-45`). `Text.computeLayout` must call `updateTextView` even in dry runs because GTK sizing reads the widget (`Text.swift:80-84`, TODO).
- Line limits are measured by laying out `limit` lines of "a" (GTK, `TextViews.swift:30-52`) or `lineHeight * limit` (AppKit `:24-31`).
- Editing controls (`TextField`, `SecureField`, `TextEditor`) are native widgets: `Gtk.Entry`, `Gtk.TextView`, `NSTextField` subclasses, UIKit controls, WinUI controls. Content syncs through `onChange`, `setContent` and `getContent` (`GtkBackend/Features/TextFields.swift`, `TextEditors.swift`), with the `changed` signal blocked while setting programmatically (`Gtk/GObject.swift:37-45` `blockableSignalNames`).

IME, BiDi, RTL, exactly:
- IME: there is no SwiftCrossUI-level IME or composition API. grep for `NSTextInputClient`, `UITextInput`, `markedText`, `preedit`, `im_context` finds only generated GTK bindings (`Gtk3/Generated/Entry.swift`, `Gtk3/Generated/IMPreeditStyle.swift`, `Gtk/Generated/EventControllerKey.swift`) and `Gtk/Widgets/TextView.swift` (`input-purpose` property `:672`). IME works to the extent that the native text widgets provide it. Custom-drawn text is not a thing here, so SwiftCrossUI itself never needs IME. Not tested anywhere I could find.
- BiDi: no SwiftCrossUI code. Shaping and reordering happen in Pango, NSTextField/CoreText, UIKit, WinUI, Android views. Text measurement and drawing go through those, so BiDi correctness is whatever the toolkit gives.
- RTL layout: not found. `LayoutSystem` has no layout-direction input. `HorizontalAlignment` and `TextAlignment` use `leading/trailing` names but GTK and AppKit map them to fixed left/right (`GtkBackend/Features/TextViews.swift:79-87`). The only layout-direction check in the repo is UIKit's trailing alignment (`UIKitBackend/UIKitBackend+Passive.swift:12-19`). `Gtk/Widgets/Fixed.swift:25-28` (generated doc text) states that `GtkFixed` does not handle RTL. GTK containers are all `Fixed` with absolute positions (`GtkBackend/Features/GenericContainers.swift:6-30`), so GTK's own RTL mirroring would not apply to SwiftCrossUI layouts. Stack ordering is never mirrored.
- Keyboard: no `keyboardShortcut`, `onKeyPress` or key-event API in `Sources/SwiftCrossUI` (grep). `onSubmit` exists (`Handlers/OnSubmitModifier.swift`). `ScrollDismissesKeyboardMode` exists (UIKit).

### 2.8 Accessibility

No cross-platform accessibility API. There are no accessibility modifiers in `Sources/SwiftCrossUI`, and the only core mention is in the doc comment of `HelpModifier.swift:7` ("accessibility hint text"). Two backends add minimal native hooks: AppKit `NSCustomButton` overrides role, press action and label (`AppKitBackend/Helpers/NSCustomButton.swift:34-49`, comment "should be improved via a future .accessibilityLabel(_:) modifier"), `RadioGroup` sets role (`Helpers/RadioGroup.swift:23`); UIKit sets `accessibilityLabel` from button text and `accessibilityHint` for tooltips (`UIKitBackend+CustomButton.swift:32-36`, `+Container.swift:86,96`). GTK, WinUI and Android: only generated bindings (`Gtk/Generated/AccessibleRole.swift`) and the native widgets' defaults. Because GTK controls are native widgets but containers are plain `Fixed`, GTK a11y tree quality is the native default; I did not test it.

### 2.9 Windowing and event loop

- Main loop ownership: the backend's `runMainLoop(_ callback)` runs first and calls back once to build the scene graph (`Core.swift:40-63` doc). AppKit calls the callback before `NSApplication.run()` (`AppKitBackend/Features/Core.swift:7-14`). GTK passes the callback into `Application.run`, because windows can only be made after `activate` (`GtkBackend/Features/Core.swift:7-40`, `Gtk/Application.swift`). WinUI sets a launch callback consumed from `WinUIApplication.onLaunched` (`WinUIBackend.swift:24-56, 208-260`). Android's entry is a `@_cdecl("AndroidBackend_entrypoint")` called from the JVM, which calls the Swift `main` and returns (`AndroidBackend.swift:15-60`). The Android backend redirects stdout/stderr to logcat with `dup2` (`:36-55`).
- Main-thread hop: `runInMainThread`: AppKit `DispatchQueue.main.async` (`Core.swift:16-20`); GTK `g_idle_add_full` (`GtkBackend/Features/Core.swift:62-84`); WinUI `dispatcherQueue.tryEnqueue` (`WinUIBackend.swift:452-456`).
- Foundation run loop pumping on non-Apple platforms: GTK's loop is not the CFRunLoop, so GtkBackend schedules a timer that runs one `RunLoop.main.limitDate(forMode:)` pass at most every 50 ms (`GtkBackend/Features/Core.swift:42-60`, disabled on macOS via `#if !os(macOS)`). Android does the same via a Kotlin `MainRunLoopTickler` calling back into Swift (`AndroidBackend/MainRunLoopTickler.swift`, `Kotlin/MainRunLoopTickler.kt`). This keeps `Task`, `Dispatch.main` and timers alive. It is polling, with up to 50 ms latency.
- Windows: `createWindow(withDefaultSize:id:)` per scene; `supportsMultipleWindows` is false on UIKit (`UIKitBackend.swift:~40`) and handled with a TODO on Android (`AndroidBackend.swift:183`). Minimum window size comes from a probing layout at zero proposal (`WindowReference.swift:~190-200`). On GTK, window content sits in a custom `GtkCustomRootWidget` (C, 119 lines) that lets SwiftCrossUI dictate minimum size and receive resize callbacks (`GtkCHelpers/gtk_custom_root_widget.c`, `Gtk/Widgets/CustomRootWidget.swift`).
- System environment: color scheme and app phase via `computeRootEnvironment` (AppKit reads `AppleInterfaceStyle` from `UserDefaults`, `Core.swift:22-28`; GTK reads the freedesktop settings portal over D-Bus, `GtkBackend/Features/Core.swift:~115-145`, `Gtk/Utility/Freedesktop.swift` 803 lines; WinUI `UISettings.colorValuesChanged`, `WinUIBackend.swift:~232`). GTK returns `.light` on macOS and Windows (`Core.swift:126` TODO).

## 3. How each backend binds to its native toolkit

### 3.1 GTK 4 (GtkBackend, Gtk, CGtk, GtkCHelpers, GtkCodeGen)

Layers:
1. `CGtk`: `systemLibrary` target, `pkgConfig: "gtk4"`, brew/apt providers (`Package.swift:~192-200`). `Sources/CGtk/module.modulemap` links `gtk-4`, `pango-1.0`, `pangocairo-1.0`, `gio-2.0`; `header.h` includes `gtk/gtk.h`, `gdk`, `gio`, `pango` and defines three D-Bus flag constants (`CGtk/header.h:1-12`). Plain Swift C interop, no hand-written header translation beyond that.
2. `GtkCHelpers`: C shims for things Swift cannot do: `gtk_custom_root_widget.c` (a `GtkWidget` subclass built with `G_DECLARE_FINAL_TYPE`, with measure/allocate overrides and a C callback for resizes), `gtk_helpers.c` (a message-dialog constructor with deprecation pragmas, and constants wrapping C macros: `SHIM_G_CONNECT_AFTER`, `SHIM_G_CONNECT_SWAPPED`, `SHIM_G_APPLICATION_HANDLES_OPEN`).
3. `Gtk`: Swift class wrappers, one per GObject type. 140 files in `Sources/Gtk/Generated/` are produced by `GtkCodeGen`; hand-written code is in `Gtk/Widgets/` (31 files, including `TextView.swift` 921 lines, `Window.swift`, `Fixed.swift`, `CustomRootWidget.swift`, `*+ManualAdditions.swift` extensions), `Gtk/Utility/` (GAction, GMenu, GFile, GListModel, Pango, CSS, `Freedesktop.swift` D-Bus portal client, `TextBuffer.swift`) and `Gtk/Callbacks/` (signal boxes). Gtk3 is the same layout with 119 generated files.
4. `GtkBackend`: implements the BackendFeatures protocols with one file per feature (45 files under `Features/`) plus helpers (`CustomLabel`, `GtkCustomButton`, `TimePicker`, `TooltipContainer`, `CustomListBox`).

Generator: `GtkCodeGen` (`GtkCodeGen.swift` 1042 lines, `GIR.swift` 400 lines) parses GIR XML with XMLCoder and emits Swift with SwiftSyntaxBuilder. Input is the `Sources/GtkCodeGen/GirFiles` git submodule (`.gitmodules`: `moreSwift/gir-files`). It maps C types to Swift (`GtkCodeGen.swift:~17-35`), emits `@GObjectProperty(named:)` properties, signal closures and enums, copies documentation comments, and has an allow list (the generated file header says "remove it from the GtkCodeGen class allow list" to hand-maintain a widget, `Gtk/Generated/Button.swift:1-4`). Known exclusions: signals `format-value`, `populate-popup`, `select-all`, `unselect-all` and interfaces Orientable, TreeModel, PrintOperationPreview, ColorChooser (`GtkCodeGen.swift:~38-80`). Regeneration: `Scripts/generate_gtk.sh` -> `generate_gtk4.sh`, `generate_gtk3.sh`, followed by `Scripts/format.sh`. CI re-generates and diffs (`check-generated-gtk-bindings` job). The contents of the allow list were not read in full.

Object model: `GObject` Swift class holds `gobjectPointer` and does `g_object_ref` in init and `g_object_unref` in deinit (`Gtk/GObject.swift:3-30`). Signals use `SignalBoxN` closure boxes passed as `user_data` with `Unmanaged.passUnretained` and kept alive in a per-object array; `deinit` disconnects all handlers (`GObject.swift:15-27, 56-90`). Property access is via property wrappers over `g_object_get/set` GValues (`Gtk/Utility/GValueRepresentable.swift`).

Layout interop: every SwiftCrossUI container is a `Gtk.Fixed` with absolute placement (`GtkBackend/Features/GenericContainers.swift`). `swap` only reorders the Swift-side array, so overlap z-order can be wrong (comment at `:16-21`).

Styling: per-widget CSS strings built from `EnvironmentValues` and loaded through `CSSProvider` (`GtkBackend.swift:~72-100`, `Gtk/Utility/CSS/`), plus one global provider set at launch (`Core.swift:13-37`).

Threading: all calls must be on the GTK main thread. `runInMainThread` uses `g_idle_add_full` (callable from any thread, glib guarantees this). `ThreadActionContext` is a plain class (`GtkBackend/Helpers/ThreadActionContext.swift`). `GtkBackend` and views are `@MainActor`. `MainActor.assumeIsolated` is used inside the C callbacks (`Core.swift:70-75`).

### 3.2 GTK 3 (Gtk3Backend, Gtk3, CGtk3, Gtk3CHelpers)

Parallel copy of the GTK 4 stack (`Package.swift:~210-235`, pkg-config `gtk+-3.0`, apt `libgtk-3-dev`). It has its own generated bindings (`Gtk3/Generated`), `CairoSurface.swift` and `Pixbuf.swift` for images, and a 152-line custom root widget in C. Differences visible in code: `Gtk3Backend/Features/CornerRadius.swift:6` (CSS corner radius does not clip), `Icons.swift:10` (some symbolic icon names missing). `Gtk3Example` and `GtkExample` are executables inside the package. The Publisher throttling logic exists because of this backend (`Publisher.swift` doc). The only backend-specific tests live here and are gated by `SCUI_TEST_GTK3BACKEND=1` (`Package.swift:~415-425`, `Tests/Gtk3BackendTests/LayoutTests.swift`).

### 3.3 AppKit (AppKitBackend)

Direct Swift use of AppKit; no bindings layer. The backend is a `@MainActor final class` (`AppKitBackend.swift:9-18`). Widgets are `NSView`s. Containers are plain `NSView` with child positions applied as Auto Layout `leftAnchor`/`topAnchor` constraints that SwiftCrossUI mutates (`Features/GenericContainers.swift:1-60`). 49 feature files, 31 helper classes (custom button, table view, split view, observable text fields, hover and tap targets, WKWebView, gradient views, menu bar). Menus: `MenuBar.setUpMenuBar` (`Core.swift:9`). Main thread hop is `DispatchQueue.main.async`. System appearance: `UserDefaults` plus `DistributedNotificationCenter` and several `NotificationCenter` observers (`Core.swift:22-70`). `NSViewRepresentable.swift` lets users embed native views, with equivalents `UIViewRepresentable`, `UIViewControllerRepresentable`, `GtkWidgetRepresentable`, `Gtk3WidgetRepresentable`, `WinUIElementRepresentable`, `AndroidViewRepresentable`.

### 3.4 UIKit (UIKitBackend)

Direct Swift use of UIKit. A `WidgetProtocol` abstraction wraps `UIView`/`UIViewController` (`Widget.swift:3-22`) and positions children with constraints against the safe-area layout guide (`Widget.swift:30-70`, `Notes/UIKitBackend.md` "Safe areas"). Notes document hit-testing and `UINavigationController` pitfalls (`Notes/UIKitBackend.md`). Conforms to fewer features than AppKit: no tables (`UIKitBackend.swift:31` placeholders), TextEditor support not verified. `supportsMultipleWindows = false` (`:~40`).

### 3.5 WinUI (WinUIBackend, WinUIInterop)

Swift bindings come from the external `moreSwift/swift-winui` package (products `WinUI`, `UWP`, `CWinRT`, `WinAppSDK`, `WindowsFoundation`), which are WinRT projections; they are not generated in this repo. All of these are `condition: .when(platforms: [.windows])` to work around a swift-build bug (`Package.swift:~252-268`). `WinUIInterop` exists only so Win32 headers import (`dummy.cpp` comment). `HWNDInterop.swift` gets `HWND` <-> `WindowId` through C function pointers loaded at runtime, adding `Window.getHWND()` (`HWNDInterop.swift:1-50`). `WinUIApplication` subclasses `SwiftApplication`, registers URL-scheme protocol activation and enforces single instance via `AppInstance.findOrRegisterForKey` (`WinUIBackend.swift:24-56`). The backend is one 2748-line file plus 9 smaller files. `runInMainThread` uses `DispatcherQueue.tryEnqueue` and `MainActor.assumeIsolated`; it relies on a "WinUI MainActor fix" (`WinUIBackend.swift:54`, internals not read). It attaches to the parent console for `print` (`Console.swift`, `runMainLoop` `:208-220`). Per-monitor DPI v2 is set at launch (`:222`). Some default metrics are hard-coded in the file (TODO `:241`, `:869`). It does not conform to `Tables` or `WebViews` per its conformance list (`WinUIBackend.swift:89-104`), and Picker support is partial (`:1253, 1280-1281`).

### 3.6 Android (AndroidBackend, AndroidBackendShim)

Swift-to-Java via swift-java and AndroidKit (`@JavaClass`, `@JavaImplementation`, `@JavaMethod`, e.g. `MainRunLoopTickler.swift`). About 55 Swift files and 35 Kotlin files (`Sources/AndroidBackend/Kotlin/`, excluded from the SwiftPM target, `Package.swift:~343`) providing custom views the Swift side wraps (custom button, container, slider, spinner, web view, date pickers, lists, gradient and path views). Android Views is used rather than Compose because it is imperative (`SwiftCrossUI.docc/Backends/AndroidBackend.md:10-12`). Entry is a JNI function (`AndroidBackend_entrypoint`). Building needs Swift 6.2+ and an Android SDK matching the toolchain exactly, and only macOS hosts are officially supported (`AndroidBackend.md`). Kotlin is formatted with ktfmt (`Scripts/ensure_ktfmt.sh`).

### 3.7 Summary table

| Backend | Interop | Generated | Hand-written | Main-thread rule |
|---|---|---|---|---|
| GtkBackend | Swift C-import of `CGtk`, 2 C shims | 140 wrapper files from GIR | Gtk widgets, utility, signals, backend | GLib main context; `g_idle_add_full` |
| Gtk3Backend | same, `CGtk3` | 119 files | same | same |
| AppKitBackend | Swift to ObjC frameworks | none | all | main queue |
| UIKitBackend | Swift to ObjC frameworks | none | all | main thread (not read in detail) |
| WinUIBackend | external swift-winui WinRT projection plus tiny C++ | external package | backend files | `DispatcherQueue` |
| AndroidBackend | swift-java/JNI, Kotlin helpers, C log shim | external | Swift plus Kotlin | JVM UI thread via entry point and tickler |

## 4. Weak spots and open problems

Likely bugs (found by reading, not by running):
- `Sources/GtkCHelpers/gtk_helpers.c:17` and `Sources/Gtk3CHelpers/gtk_helpers.c:17`: `SHIM_G_CONNECT_SWAPPED = G_CONNECT_AFTER`. Looks like a copy-paste error; the constant never equals `G_CONNECT_SWAPPED`. I did not check whether anything uses it.
- `GtkBackend/Features/Core.swift:80-81, 108-109` and `Gtk3Backend/Features/Core.swift:100-101, 127-128`: `Unmanaged.passRetained(action)` is paired with `takeUnretainedValue()` in the callback and an empty destroy-notify (`{ _ in }`), so each `runInMainThread` call leaks one `ThreadActionContext` and its closure. Every observation-driven update goes through `runInMainThread`, so the leak is proportional to update count.
- `GtkBackend/Features/Core.swift:42-60`: polling Foundation run loop every up to 50 ms on non-macOS (see 2.9).

Core-level TODOs:
- `Views/Text.swift:80` (dry-run widget mutation to satisfy GTK sizing), `Views/Slider.swift:73,82`, `Views/TextField.swift:97`, `Views/SecureField.swift:38` (backends cannot give ideal control widths), `Views/ToggleButton.swift:30`, `Views/_BuiltinPickerImplementation.swift:51` (sizing relies on `naturalSize`), `Views/Table.swift:92` (no ideal size), `Views/SplitView.swift:92` (fixedSize), `Views/VStack.swift:63` (layout caching should be a node feature), `Views/Image.swift:87` (errors dropped), `Views/ForEach.swift:178,369`, `Views/Menu.swift:98,195`, `Views/EitherView.swift:188`, `Views/OptionalView.swift:27`, `Views/AnyView.swift:39`, `Views/Modifiers/Handlers/OnChangeModifier.swift:23,33`, `Views/Modifiers/Layout/BackgroundModifier.swift:81`, `Values/AppPhase.swift:14`, `Values/Font.swift:299`, `Values/Icon.swift:7`, `Scenes/WindowReference.swift:172`, `_App.swift:3,37`, `View.swift:29`.
- `Views/HorizontalControlSpacer.swift:8`: `HStack` wrapper as "workaround for #728".
- `SwiftCrossUIMacrosPlugin/HotReloading/HotReloadableAppMacro.swift:80`, `HotReloadableExprMacro.swift:21`.
- Dynamic-property discovery by byte comparison (`State/DynamicKeyPath.swift`) can fail when two properties hold equal bit patterns and silently falls back to a much slower path (`Implementation details.md`).
- `EnvironmentValues` observable lookup `fatalError`s on type mismatch (`EnvironmentValues.swift:~48`). `BaseStubs` defaults `fatalError` (`BaseStubs.swift`).
- Many `@unchecked Sendable` and `MainActor.assumeIsolated` uses (for example `GtkBackend/Features/Core.swift`, `WinUIBackend.swift:452`).

Backend gaps (TODO or code evidence):
- Sidebar toggling is unimplemented on AppKit, GTK, GTK3, WinUI: `AppKitBackend/Features/SplitViews.swift:86`, `GtkBackend/Features/SplitViews.swift:71`, `Gtk3Backend/Features/SplitViews.swift:72`, `WinUIBackend.swift:1513`.
- `preferredColorScheme` unsupported on GTK, GTK3 and UIKit: `GtkBackend/Features/CoreWindowing.swift:40`, `Gtk3Backend/Features/CoreWindowing.swift:39`, `UIKitBackend/UIKitBackend+Window.swift:94`.
- GTK: no scale-factor tracking (`CoreWindowing.swift:110,119`), no fullscreen detection (`:59`), hard-coded 25 px menu-bar height (`:133`), no theme-change reaction on non-Linux (`Core.swift:126,139`), `WindowBehaviors` partly broken on macOS (`WindowBehaviors.swift:12,15`), button label colour ignores environment (`StringLabelButtons.swift:16`), no icons from libadwaita (`Icons.swift:7`), `TimePicker` helper incomplete (`Helpers/TimePicker.swift:6`), `PopoverMenu` quirk (`Gtk/Widgets/PopoverMenu.swift:156`), CSS parsing errors not surfaced (`Gtk/Utility/CSS/CSSProvider.swift:32`), `Window.swift:50` default size.
- AppKit: file dialog `allowedContentTypes` ignored (`FileOpenDialogs.swift:18`, `FileSaveDialogs.swift:18`), `Slider` `decimalPlaces` (`Sliders.swift:17`), list sizing guess (`SelectableListViews.swift:42`).
- UIKit: file picker content types ignored, ref issue #235 (`UIKitBackend+FilePicker.swift:37`); no tables (`UIKitBackend.swift:31`); split-view column detection broken (`UIKitBackend+SplitView.swift:133,146,191`); accent colour fallback (`UIKitBackend+CustomButton.swift:86`); scale factor (`UIKitBackend.swift:219,228`).
- WinUI: Picker/ComboBox incomplete (`WinUIBackend.swift:1253,1280-1281`), font design (monospace) ignored (`:948`), foreground colour ignored somewhere (`:2174`), scale factor (`:555,565`), fullscreen (`:339`).
- Android: single-window only (`AndroidBackend.swift:183`), window theme (`:188`), navigation titles (`:205`), orientation and config changes (`:263`), segmented picker (`+Pickers.swift:30`), sheet detents and background (`+Sheets.swift:51`), date picker XML resources (`+DatePickers.swift:103`).
- Inspection: `Picker.inspect` broken after the PickerStyle refactor on AppKit, GTK, UIKit, WinUI (`InspectionModifiers.swift:49` or `:65` in each backend).
- Generator: signals `notify::` hacked in (`GtkCodeGen.swift:445`), type handling gaps (`:776-802, 883, 917`), doc comment links (`:380`), integer property wrapper (`GValueRepresentable.swift:10` in both Gtk and Gtk3).
- Cross-cutting: no animation, no accessibility API, no RTL, no rich text, no localisation, no keyboard shortcuts, no drag and drop or clipboard API (grep found none in the core view/modifier list; not exhaustively verified).
- Dead code: Curses, Qt, LVGL backends (see section 1). `DummyBackend` lacks ProgressBars, ProgressSpinners and TextEditors (`DummyBackend/UnimplementedFeatures.swift:3-4`, "FIXME: Implement them so we can test them").
- Build-system friction written into `Package.swift`: parent-process sniffing to detect Xcode (`:25-37`) and dropping AndroidBackend under it; a swift-log version split by compiler (`:371-386`); WinUI deps conditional on platform; the library `type:` set by environment variables (`:86-120`). The package manifest depends on process environment, so resolved graphs differ by environment.

## 5. Testing and CI

**Unit tests** (`Tests/SwiftCrossUITests/`, Swift Testing framework (`import Testing`), 1568 lines in total across `Tests/`): layout (`Layout/StackLayoutTests.swift`, `StackContextRendersDifferently.swift`, regression for #328), `ForEachTests`, `GradientTests`, `MenuTests`, `PublisherTests`, macro expansion tests (`EntryMacroTests`, `ObservableObjectMacroTests`, using `SwiftSyntaxMacrosTestSupport`), and `SwiftCrossUITests.swift`. Helpers build a view graph on `DummyBackend` and inspect the resulting widget tree, e.g. `ViewGraphHelpers.committedNode(for:)` and `locateDescendant` (`Helpers/`, used in `StackContextRendersDifferently.swift:50-60`). Snapshot/visual tests: not found. The only "snapshot" in the repo is the hot-reload state snapshot (`SwiftCrossUITests.swift` exercises `ViewGraphSnapshotter`; `Tests/` grep for "snapshot" matches only that file).

`DummyBackend` gives deterministic text metrics (character width = 2/3 point size, `DummyBackend/Features/TextViews.swift:20-45`), so layout tests do not depend on a toolkit. The test target links `AppKitBackend` on macOS only (`Package.swift:~190`).

**Per-backend tests.** Only `Tests/Gtk3BackendTests/LayoutTests.swift` (one test, issue #464), compiled only when `SCUI_TEST_GTK3BACKEND=1`, and disabled on macOS because of a roughly 30% autorelease-pool crash (`LayoutTests.swift:8-16`). No tests exist for AppKit, UIKit, WinUI, Android or Gtk4 backends themselves.

**Runner.** `Scripts/test.sh` runs `swift test --test-product swift-cross-uiPackageTests` because plain `swift test` builds every target and fails (comment in script).

**Benchmarks.** `Benchmarks/LayoutPerformanceBenchmark` (swift-benchmark; `SCUI_BENCHMARK_VIZ=1` renders cases in a real backend). Not run in CI as far as I could see (the workflow has no benchmark job).

**CI** (`.github/workflows/build-test-and-docs.yml`, 653 lines; runs on push to main and on PRs). A `check_file_changes` job computes which platform jobs a PR needs by diffing paths (`:13-60`); on main everything runs. Jobs:
- `macos` (macos-15, Xcode 16.4 / Swift 6.1.2): builds SwiftCrossUI, PortingKit and AppKitBackend, installs gtk4 and gtk+3 via brew, runs tests with `SCUI_TEST_GTK3BACKEND=1`, builds remaining targets and examples (`:62-125`).
- `linux` (matrix, Swift 6.1.0): builds GtkCodeGen, SwiftCrossUI, GtkBackend, Gtk3Backend, runs tests under `xvfb-run`, builds examples (`:460-552`).
- `windows` (windows-latest): vcpkg dependencies (gtk and pango; a workaround for a checksum failure caused by Anubis, `:421`), builds SwiftCrossUI, PortingKit, WinUIBackend. It builds only; no tests (`:385-458`).
- `android` (macos-15, Swift 6.3 snapshot via Swiftly, Android SDK): builds SwiftCrossUI, PortingKit, examples and AndroidBackend (`:178-298`). Build only.
- `uikit` (macos-15, `xcodebuild`): build only (`:299-384`).
- `apitool`: runs API analysis and stub generation (`:126-150`).
- `check-generated-gtk-bindings`: regenerates GTK bindings and fails on diff (`:152-176`).
- `assemble-docs` and `deploy-docs`: DocC per module, merged and published to Pages (`:553-653`). Reusable actions: `.github/actions/compile-docs`, `extract-symbol-graphs`.
- Other workflows: `check-formatting.yml` (swiftformat), `swiftlint.yml`, `reject-ai-co-authors.yml`. Configs: `.swiftformat`, `.swiftlint.yml`. Local helpers: `Scripts/format_and_lint.sh`, `Dockerfile` (swift:latest plus libgtk-3-dev for Linux repros).

Net: behavioural coverage is almost entirely core logic against DummyBackend; real-toolkit behaviour is verified by compilation only, plus one Gtk3 layout test. Examples (`Examples/Sources/`, about 22 apps such as `CounterExample`, `ControlsExample`, `SpreadsheetExample`, `StressTestExample`, `WindowingExample`, `WebViewExample`) are build-checked in CI and run by hand with Swift Bundler (`README.md:90-110`, `Examples/Bundler.toml`).

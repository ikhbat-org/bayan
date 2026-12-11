# Per-instance state for an Objective-C class built from Bayān: design options

Snapshot: 2026-12-11; not maintained. Brief `docs/handoffs/2026-12-11-1500-ccc-objc-instance-state.md`, input to owner
decision 2a (`docs/handoffs/2026-12-11-owner-decisions-pending.md`, entry 2). Inputs: spec §4.2, §13.10, §18, §18.1;
`docs/design/2026-12-11-ffi-state-and-pointers.md`; `docs/design/2026-12-10-stored-callbacks-options.md` (round 2
(e)2, (e)6, fix 1, tasks 6–8); `docs/specs/023-spec-catch-up/`; `runtime/bayan-rt.h`. No `src/` change.

## The problem

Lawh builds an `NSView` subclass at run time: `objc_allocateClassPair`, `class_addMethod` with `@exportC` functions as
IMPs, `objc_registerClassPair`. AppKit calls `drawRect:` as `drawRect(self, _cmd, dirty)`. The IMP gets `self` and
nothing else, so it has to find that view's Bayān state from `self`. The §18.1 registry turns a key back into the
handler (`Owned<dyn I>`), but the key still has to be stored on the view somewhere. Neon's point holds: without that
storage the registry does not unblock AppKit. This doc covers the storage.

Every option below has two halves:
1. **A pointer-sized slot per object** that holds the key. This part is plain Objective-C runtime calls, and most of
   it runs on `dev` today.
2. **The key and its handler** (§18.1). The registry runtime is on `dev` (`byn_cb_*`, `runtime/bayan-rt.h:326`, 023
   task 6, with its runtime C tests). The language half is not: `ScopedKey` and the other key types are
   `error BYN2002: unknown type` (probe `key-local`), and `Callbacks.reserve`, arming and `Callbacks.call` (tasks 7
   and 8) are not built.

## What was run

Stage 1 was built with `bash scripts/bootstrap-build.sh` on this branch's base (d6924587f). The probes are in
`tmp/probes-objc/<name>/main.byn`, run with `bayan run` (stage 1) on Linux. Nothing ran on macOS or against the
Objective-C runtime.

| Probe | What it stands for | Result |
|---|---|---|
| `ivar-offset` | write and read a `u64` at `obj + 16` of a `calloc`'d block: `bitcast<c_void*>(bitcast<u64>(obj) + 16)`, then `memcpy` in and out | runs, prints `30064771075` (`0x700000003`) |
| `out-voidptr` | `strtol(c"42abc", out end, …)` with `out c_char*? end`, the shape of `object_getInstanceVariable`'s `void** outValue` | runs, prints `42 true` |
| `cb-struct` | a function-typed `extern` parameter `(c_void*, c_void*, Rect) -> void` with a `@cLayout Rect` by value, and an `@exportC` IMP of that shape | `bayan check` is clean; nothing called it, since no C caller was linked |
| `key-local` | `ScopedKey<IDraw>` as an `extern` result | `error BYN2002: unknown type `ScopedKey`` |

Locals on `dev` are name-first (`var end: c_char*?`); the type-first form is BYN1043 there. As the brief asks, the
examples below are type-first (`let c_void*? slot = …`, the L22 form on `feat/l22-land`) and were not compiled. Names the
spec does not give (the arming method, `reserved.key`) are marked as placeholders where they first appear.

## Objective-C runtime functions cited

These are from `<objc/runtime.h>` and `<objc/message.h>` as I know them. **None was checked against a current SDK
header in this session** (no macOS machine, and Apple's site is outside the network allowlist).

| Declaration | Note |
|---|---|
| `Class objc_allocateClassPair(Class superclass, const char *name, size_t extraBytes)` | `extraBytes` is for indexed ivars on the *class and metaclass objects*; it is not per instance |
| `void objc_registerClassPair(Class cls)` | |
| `BOOL class_addIvar(Class cls, const char *name, size_t size, uint8_t alignment, const char *types)` | only between allocate and register; `alignment` is log2 (8 bytes is `3`) |
| `BOOL class_addMethod(Class cls, SEL name, IMP imp, const char *types)` | |
| `Ivar class_getInstanceVariable(Class cls, const char *name)` | |
| `ptrdiff_t ivar_getOffset(Ivar v)` | |
| `id object_getIvar(id obj, Ivar ivar)` / `void object_setIvar(id obj, Ivar ivar, id value)` | documented for object-typed ivars; see (a) |
| `Ivar object_getInstanceVariable(id obj, const char *name, void **outValue)` / `Ivar object_setInstanceVariable(id obj, const char *name, void *value)` | unavailable under ARC, which does not concern C callers; looks the name up on every call |
| `void objc_setAssociatedObject(id object, const void *key, id value, objc_AssociationPolicy policy)` / `id objc_getAssociatedObject(id object, const void *key)` | `objc_AssociationPolicy` is `uintptr_t`: `ASSIGN` 0, `RETAIN_NONATOMIC` 1, `COPY_NONATOMIC` 3, `RETAIN` 01401, `COPY` 01403 |
| `SEL sel_registerName(const char *str)` | a SEL is a stable unique address for the life of the process |
| `id class_createInstance(Class cls, size_t extraBytes)` / `void *object_getIndexedIvars(id obj)` | per-instance extra bytes; see (d) |
| `id objc_msgSendSuper(struct objc_super *super, SEL op, ...)`, `struct objc_super { id receiver; Class super_class; }` | for `[super dealloc]` in a `dealloc` IMP; each call goes through an `extern` declaration with the exact non-variadic prototype, as arm64 requires |
| `id objc_retain(id)` / `void objc_release(id)` | exported by libobjc; `CFRetain`/`CFRelease` are the documented alternative |

`BOOL` is `signed char` on x86_64 and `bool` on arm64. Declaring it `c_schar` in Bayān reads the right byte on both
(unchecked). What happens in objc4 for non-object ivars and `ASSIGN` associations, stated in (a) and (b), comes from
memory of the objc4 source and was not re-read.

## The key shape: which key type a view holds

Rules 2 and 3 of §18.1 already allow most of this. The IMP's function type mentions no key type, so `class_addMethod`
takes a stateless function (rule 4). The key goes onto the view through a separate `extern` whose signature has a key
type in it, which rule 2 allows. Of the six key types, two fit a view:

- **`UnregisterKey<I>`, with Bayān owning a retain on the view (recommended).** Lawh's node holds a
  `Registration<ViewRef>`, where `ViewRef` is a `@cLayout` struct holding the view pointer. Dropping the registration
  calls the unregister function (rule 9): it clears the slot, then calls `objc_release(view)`. Because Bayān holds a
  +1, the view cannot be deallocated while the key is live, so `dealloc` needs no hook. The view does not retain
  anything in Bayān (the key is not an object), so this creates no cycle.
- **A dealloc-driven release, with AppKit owning the view.** The view's `dealloc` IMP (or a sentinel, (b′) below)
  would release the key. Under the current rules this is `NotifyKey`, whose release is `Callbacks.notify` passed to C
  as a `CallbackNotify` (rules 3 and 5). No rule lets a Bayān IMP call `notify` itself. `dealloc` also runs on the
  thread that did the last `release`, which AppKit does not promise is the main thread. A release there breaks
  rule 15, and round 2's fix 1 already records a foreign-thread destroy-notify as not bindable. This needs a new rule,
  so it is an open question below.

**Stale keys.** Under rule 13, a generation mismatch panics `callback on a released registration`. The unregister
clears the slot before the release (rule 9: `closing`, unregister, then release), so a correct binding never reads a
stale key. A stale key can come only from a copy or a missed clear, and the panic is the right result. An empty slot
(`0`: allocation zero-fills, and every option starts at "absent") means "no state yet". The IMP then does the default
(calls super or draws nothing). It does not call `Callbacks.call`.

**Gap shared by (a)–(b).** A key is "never null" (rule 2), and the spec does not say what a C NULL into a key type
does. Q1341 has a NULL into `T*` trap, so a cleared slot read as `UnregisterKey<I>` would trap. Two ways out: (i)
allow `K?` in an `extern` result and in `out` parameters, with NULL arriving as `null` as it does for `T*?`; or (ii)
read the slot as `c_void*?` (or `u64`), narrow away `null` (or `0`), and `bitcast` it to the key in `unsafe`. Rule 2 already says a key converts
"only through `bitcast` in `unsafe`". (ii) needs no new rule, provided a `bitcast` expression passed straight to
`Callbacks.call` does not count as "writing" the key type outside the places rule 2 lists. (i) is cleaner.

**Threads.** AppKit calls `drawRect:` on the main thread unless the view opts into `canDrawConcurrently` (off by
default). The registering worker must be the main thread for rule 13's thread check to pass. On `dev`, worker 0 is the
thread that started the program (`runtime/bayan-rt.c:8052`). The slot also needs `Io.Hosted` (rule 23) so that fibers
run inside the AppKit run loop. That is a separate item; this doc does not need it.

## (a) An ivar added before `objc_registerClassPair`

```csharp
@link(framework: "AppKit", os: .macos)
extern c {
    @cName("objc_getClass") c_void*? getClass(cstr name)
    @cName("objc_allocateClassPair") c_void*? allocateClassPair(c_void* superclass, cstr name, c_size extraBytes)
    @cName("class_addIvar") c_schar addIvar(c_void* cls, cstr name, c_size size, c_uchar log2Align, cstr types)
    @cName("class_addMethod") c_schar addDrawRect(c_void* cls, c_void* sel,
        (c_void*, c_void*, CGRect) -> void imp, cstr types)
    @cName("objc_registerClassPair") void registerClassPair(c_void* cls)
    @cName("sel_registerName") c_void* sel(cstr name)
    @cName("class_getInstanceVariable") c_void*? instanceVariable(c_void* cls, cstr name)
    @cName("object_getIvar") c_void*? loadSlot(c_void* obj, c_void* ivar)                 // see "Reading" below
    @cName("object_setIvar") void storeKey(c_void* obj, c_void* ivar, UnregisterKey<IView> key)   // rule 2
    @cName("object_setIvar") void clearSlot(c_void* obj, c_void* ivar, c_void*? none)
}

interface IView {
    void draw(ref this, CGRect dirty)
}

c_void* makeViewClass() {
    unsafe because "class setup runs once, on the main thread, before any instance exists" {
        let c_void* cls = allocateClassPair(getClass(c"NSView")!, c"LawhView", c_size(0))!
        let _ = addIvar(cls, c"bayanKey", c_size(8), c_uchar(3), c"^v")       // before registerClassPair
        let _ = addDrawRect(cls, sel(c"drawRect:"), drawRect, c"v@:{CGRect={CGPoint=dd}{CGSize=dd}}")
        registerClassPair(cls)
        return cls
    }
}

@exportC("lawh_draw_rect")
void drawRect(c_void* self, c_void* cmd, CGRect dirty) {
    unsafe because "self is a LawhView; its bayanKey ivar holds 0 or a live key" {
        let c_void*? slot = loadSlot(self, viewIvar())
        if slot is null {
            return                                                 // no state attached yet
        }
        Callbacks.call(bitcast<UnregisterKey<IView>>(slot), else: (), h => h.draw(dirty))   // option (ii) above
    }
}
```

`viewIvar()` stands for the `Ivar` from `class_getInstanceVariable`. With no module storage it cannot be cached, so
it is either looked up on every call (a hash lookup in libobjc) or replaced by `object_getInstanceVariable` with the
name. Attaching: `let reserved = Callbacks.reserve(move canvas)`, then `storeKey(view, ivar, reserved.key)`, then arm
(`reserved.arm(ViewRef { view: view }, unregister: detachView)`; `key` and `arm` are placeholder names, since the spec
names neither). `detachView` calls `clearSlot(view, ivar, null)`, then `objc_release`.

**Reading the slot (decision 2b).** Three ways, and two of them need nothing from 2b:
1. `object_getIvar` declared as returning `c_void*?`. In objc4, for an ivar of unknown memory management (any
   non-object type such as `^v`), it reads a pointer-sized value at the ivar's offset. Apple documents it for object
   ivars only. Runs today as an `extern` call (unchecked on macOS).
2. `object_getInstanceVariable(obj, c"bayanKey", out c_void*? value)`. This is the `out T*?` shape that probe
   `out-voidptr` runs, and it is in Apple's API for any ivar type. It costs a name lookup per call.
3. `ivar_getOffset` plus a read at `self + offset`. Today that is `bitcast` arithmetic and `memcpy` (probe
   `ivar-offset` runs it). With 2b's `p.value` it becomes one `unsafe` read through a `u64*`. 2b is needed only for
   this route.

`object_setIvar` on a non-object ivar stores the value as is: no retain, no barrier (objc4, unchecked).

| | |
|---|---|
| On `dev` today | class pair, `class_addIvar`, `class_addMethod` with an `@exportC` IMP (rules 1 and 4, built in 0.5.2; struct-by-value callback parameters pass `bayan check`, see `cb-struct`), and slot reads and writes by routes 1–3. Missing: key types, `reserve`/arm/`call` (023 tasks 7–8), and the NULL-key rule. |
| Threads | main thread only; rule 13 checks it on every call |
| `dealloc` | not reached while Bayān holds the retain (`UnregisterKey` shape); the registration's drop frees the slot |
| Stale key | cleared before release, so the generation check catches only a binding bug, with a panic |
| Win32 | the same shape: `WNDCLASSEXW.cbWndExtra = 8` at `RegisterClassExW` (the ivar), `SetWindowLongPtrW(hwnd, 0, key)` / `GetWindowLongPtrW(hwnd, 0)`; or the slot every window has, `GWLP_USERDATA` (−21), which is yours for a class you register. Teardown is `WM_NCDESTROY`. Messages before the key is set (`WM_NCCREATE`, `WM_CREATE`) can carry it in `CreateWindowExW`'s `lpParam`, but reading `CREATESTRUCTW*` needs 2b or `memcpy`. A window procedure runs on the window's thread (cross-thread `SendMessage` is marshaled there), which fits rule 17. `LONG_PTR` is `c_longlong` on Win64. |
| COM | a Bayān-made COM object is a block whose first word is the vtable pointer. The key is a field after it, read at a fixed offset as in route 3. Two blocks: the vtable is a `@cLayout` struct of function pointers, which BYN2890 refuses (Q1379, pending); and free-threaded or MTA objects are called on any thread, which rule 13 panics on (only STA fits). Teardown is `Release` reaching 0. |
| Cost | binding code only, in Lawh, once tasks 7–8 land, plus the NULL-key rule (a small spec edit, a `diag/` and a `run/` case). Nothing macOS-specific in the compiler. |

## (b) Associated objects

```csharp
extern c {
    @cName("objc_setAssociatedObject") void associate(c_void* obj, c_void* key, UnregisterKey<IView> value,
        c_ulong policy)
    @cName("objc_setAssociatedObject") void dissociate(c_void* obj, c_void* key, c_void*? none, c_ulong policy)
    @cName("objc_getAssociatedObject") c_void*? associated(c_void* obj, c_void* key)
}

// attach: associate(view, sel(c"bayanKey"), reserved.key, c_ulong(0))      // OBJC_ASSOCIATION_ASSIGN
// IMP:    let c_void*? slot = associated(self, sel(c"bayanKey"))           // then as in (a)
```

The association key must be a stable unique address. Bayān has no module statics to take the address of, so a SEL
from `sel_registerName` serves (the usual idiom uses `@selector(...)` or `_cmd`).

- **Raw value, `ASSIGN` (0).** The runtime stores the pointer-sized value and never messages it (objc4, unchecked).
  Apple types the value as `id`, so storing a non-object goes beyond the documented contract.
- **Boxed in `NSNumber`, `RETAIN_NONATOMIC` (1).** Stays inside the contract, but costs two more `objc_msgSend`
  externs (`numberWithUnsignedLongLong:`, `unsignedLongLongValue`) and an autoreleased object per attach. The box is
  released when the object is destroyed, which frees the `NSNumber` but not the registry slot. It gains nothing over
  `ASSIGN` beyond conforming.
- **(b′) A sentinel object.** Associate, `RETAIN`ed, an instance of a tiny Bayān-built `NSObject` subclass whose ivar
  holds the key and whose `dealloc` IMP releases the key. This gives a dealloc hook on objects whose class Bayān did not
  build (`NSWindow`, views from a nib). It is the dealloc-driven shape, with that shape's limits: associations are
  removed during object destruction, on whatever thread did the last `release`, and Bayān has no rule for releasing a
  key from an IMP.

| | |
|---|---|
| On `dev` today | everything except the key half, as in (a). No pointer read is needed, so 2b plays no part. |
| Threads | as (a) for calls; (b′)'s release thread is not controlled |
| `dealloc` | `ASSIGN`/`NSNumber`: no hook, so the `UnregisterKey` shape with a retain is still needed. (b′): the hook, on an unknown thread. |
| Stale key | as (a): `dissociate` (set `null` under the same key) in the unregister |
| Win32 | `SetPropW(hwnd, L"bayanKey", key)` / `GetPropW` / `RemovePropW`, removed by `WM_NCDESTROY` at the latest. Same thread rule. |
| COM | no general equivalent: `IUnknown` has no per-object property bag |
| Cost | as (a). One association-table lookup per call (a global hash keyed by object, behind a lock in objc4) against (a)'s direct load. It works on classes Bayān did not build. |

## (c) A Bayān side table keyed by `self`'s address

```csharp
@threadLocal var Map<u64, Owned<dyn IView>> views = []          // 2a option (b): §4.2 module storage

@exportC("lawh_draw_rect")
void drawRect(c_void* self, c_void* cmd, CGRect dirty) {
    unsafe because "the address is used as a map key only" {
        let u64 at = bitcast<u64>(self)
        if views.get(at) is Owned<dyn IView> h {                 // sketch: a ref into the map entry
            h.draw(dirty)
        }
    }
}
```

The state sits in the map, and the registry is not involved. The examples above put the key in the object; this one
uses the object's address as the key.

| | |
|---|---|
| On `dev` today | nothing: a module `var` is BYN2013/BYN2015, and `@threadLocal` is BYN1069 (`2026-12-11-ffi-state-and-pointers.md`, gap 1). Needs 027 T251, T263–T265. |
| Threads | per-worker copies; the main thread sees worker 0's copy. A call on another thread finds an empty map and draws nothing, silently, where (a) and (b) panic. |
| `dealloc` | **required.** A freed view's address is reused by the next allocation. If the entry is not removed by a `dealloc` IMP (or the retain-until-remove discipline of (a)), a new view inherits the old state. No generation check can see this, because the address is the key. |
| Stale key | the address-reuse case above; nothing detects it |
| Re-entry | the IMP holds a `ref` into the map while it calls AppKit, and AppKit can re-enter another IMP that takes `ref views` again: two mutable borrows of one place. §13.10 covers a `@threadLocal` borrow across a suspend point (BYN6021), but says nothing about one held across an `extern` call that calls back in. The registry has the depth check (rule 13) for this case. **Spec gap.** |
| Win32 / COM | the same table works for `HWND` and COM `this`, with the same address-reuse and re-entry problems |
| Cost | the 027 tasks above, plus a re-entry rule. It leaves app state outside the registry's ownership, the concern Neon raised. |

## (d) Other runtime mechanisms

- **Per-instance extra bytes.** `class_createInstance(cls, 8)` and `object_getIndexedIvars(self)`. This works only
  for instances Bayān allocates itself (not nib or AppKit-made ones). `+alloc` is bypassed, and reading the bytes is
  route 3 of (a). Strictly worse than (a).
- **An existing property used as a slot.** `NSControl.tag`, or `NSView.identifier` as a string. These clash with
  their real uses (autosave, state restoration, `viewWithTag:`). Rejected.
- **A C shim** (`build.addCSource`) that defines the class, the ivar and accessors in C. Lawh's current C-side table is
  this kind of thing. It does not take the class out of Bayān's hands, and it does not solve the key half.
- **One view per window**, with state reached from the window: this moves the problem to `NSWindow`, which is (b) or (b′).

## Comparison

| | (a) ivar | (b) associated | (c) side table |
|---|---|---|---|
| Slot storage runs on `dev` | yes | yes | no (027 phase 2) |
| Needs 023 tasks 7–8 | yes | yes | no |
| Needs 2b (`p.value`) | no (route 3 only) | no | no |
| Stale state detected | yes (generation) | yes (generation) | no (address reuse) |
| Re-entry checked | yes (rule 13) | yes | no (spec gap) |
| Classes Bayān did not build | no | yes | yes, with a `dealloc` hook |
| Win32 analog | `cbWndExtra` / `GWLP_USERDATA` | `SetPropW` | same table |
| COM | blocked by Q1379 for any Bayān COM object | none | same table |

## Recommendation

**(a) with the `UnregisterKey` shape: an `^v` ivar added before `objc_registerClassPair`, read with
`object_getIvar` (or `object_getInstanceVariable`), and Bayān holding a retain on the view for as long as the
registration lives.** It fits §18.1 as decided: generation, thread and re-entry checks on every call, and no `dealloc`
hook. It needs no pointer reads, so 2b does not block it. It carries over directly to Win32 (`cbWndExtra` or
`GWLP_USERDATA`). It also confirms Neon's 2a pick, registry first: the storage half already runs. What blocks Lawh P6
is 023 tasks 7–8 and a one-line rule for a NULL read into a key. No "separate macOS spec" is needed for the ivar
itself. It is ordinary binding code in Lawh on top of §18.1.

Use (b) only for objects whose class Bayān did not build. Do not build (c) for per-view state: address reuse and the
unchecked re-entry make it unsound for this use. §4.2 module storage keeps its own uses (counters, caches), but it
should not hold per-object state.

## Questions for the owner

1. **A cleared slot read as a key.** (i) allow `K?` in `extern` results and `out` parameters, with NULL arriving as
   `null` (as Q1341 does for `T*?`); or (ii) read as `u64`/`c_void*?` and `bitcast` after a zero check, under rule 2
   as written. Conservative: (ii), with no new rule. Recommended: (i), since it keeps raw bits out of binding code.
2. **Dealloc-driven release** (a view AppKit owns; (b′)). (a) not supported now: bindings retain the object and use
   `UnregisterKey` (conservative, what this doc recommends); (b) a rule that lets an IMP release its own key on the
   registering thread, with a panic on a foreign one. This is close to round 2's open foreign-thread destroy-notify
   item.
3. **`@threadLocal` borrows across a re-entrant `extern` call** (affects (c), and 2a option (b) generally). The spec
   is silent. Conservative: treat an `extern` call while a `@threadLocal` borrow is live like a suspend point
   (BYN6021). This is a design question for 027 phase 2 and does not block this doc's recommendation.

Following `2026-12-11-ffi-state-and-pointers.md`, these stay in this doc. No entries were added to
`docs/bayan-questions.md`.

## Unverified

- Every Objective-C declaration above, the policy values, and the objc4 behaviour of `object_getIvar`/`object_setIvar`
  on non-object ivars and of `ASSIGN` with a non-object value: from memory, not checked against an SDK header or the
  objc4 source.
- Nothing ran on macOS. `cb-struct` was checked, not called: a `@cLayout` struct by value in a callback type passes
  semantics, but its C ABI with a real caller was not exercised.
- The Win32 and COM notes (`cbWndExtra`, `GWLP_USERDATA` = −21, `SetPropW`, `WM_NCDESTROY` order, apartment rules) are
  from memory.
- The examples in (a)–(c) use unbuilt names (`Callbacks`, the key types, arming) and type-first locals, and were not
  compiled.

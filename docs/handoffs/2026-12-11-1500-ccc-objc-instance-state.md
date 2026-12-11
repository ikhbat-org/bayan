# Brief (ccc): design doc, per-instance state for an Objective-C class built from Bayān

Status: open
Release: unscheduled (input to owner decision 2a)
Sources: `docs/design/2026-12-11-ffi-state-and-pointers.md`; `docs/handoffs/2026-12-11-owner-decisions-pending.md` entry 2

**Branch:** `docs/objc-instance-state`, off `dev`. Push that branch only; do not merge, do not touch `dev` or `main`.

## Goal
Lawh builds an NSView subclass from Bayān (`objc_allocateClassPair` + `class_addMethod`, IMPs are `@exportC` functions).
AppKit calls `drawRect:(self, _cmd, dirty)`; the IMP gets only `self` and must reach that view's Bayān state. The owner's
pending decision 2a (`docs/handoffs/2026-12-11-owner-decisions-pending.md`, entry 2) leans to the §18.1 callback registry
(a generation-checked key that turns back into an `Owned<dyn I>`); Neon noted the registry alone cannot unblock AppKit
without a way to store the key on the view. This doc lays out that way so the owner can decide with it in hand.

Write `docs/design/2026-12-11-objc-instance-state.md` (a snapshot doc: `Snapshot:` line in its first ten lines; add it to
the snapshot list in `scripts/docs/check.sh`, rule (h)).

## How
1. Read `AGENTS.md`, `docs/design/2026-12-11-ffi-state-and-pointers.md`, spec §18 (`docs/bayan-spec.md`, FFI, §18.1
   registry) and §4.2, and `docs/specs/023-*/` for what FFI supports today.
2. Cover these options, each with a Bayān code sample (type-first locals, no `fn`; examples in the style of the spec),
   what exists on `dev` today, what is missing, and cost:
   (a) `class_addIvar` before `objc_registerClassPair` holding a registry key (`u64`), read with `object_getIvar` /
       `ivar_getOffset` + pointer read; note what pointer reads need (decision 2b);
   (b) `objc_setAssociatedObject` / `objc_getAssociatedObject` with a key, storing the registry key boxed in an
       `NSNumber` or as a raw pointer-sized value; retain/assign policy and lifetime;
   (c) a side table in Bayān keyed by `self`'s address (`@threadLocal` map, decision 2a option (b)); lifetime on `dealloc`;
   (d) anything else the runtime offers that fits.
   For each: thread rules (AppKit main thread), what happens on `dealloc` (who frees the registry entry), what a stale key
   does (generation check), and whether it works the same for Win32 (`SetWindowLongPtr(GWLP_USERDATA)`) and COM.
3. Never guess an Objective-C runtime function name or signature: cite Apple's `objc/runtime.h` declarations as you know
   them and mark anything you could not check. No code changes in `src/`. If you probe the compiler, build stage 1 with
   `scripts/bootstrap-build.sh` and say what ran.
4. End with a short recommendation and the open questions for the owner. Add a progress-log entry in
   `docs/bayan-progress-log.md`. Commit (conventional prefix, no AI attribution), push the branch.

## Report (last message)
The doc path, the options with one line each, the recommendation, anything left unverified.

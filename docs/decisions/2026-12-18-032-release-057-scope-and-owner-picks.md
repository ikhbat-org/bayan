# Decision 032: the scope of 0.5.7, and the owner's picks of 2026-12-18

Status: decided
Release: 0.5.7
Sources: the owner's reply of 2026-12-18 to the status update; `docs/handoffs/2026-12-17-owner-digest-neon.md`; `docs/plans/2026-12-16-057-060-lawh-bayancc-filc-roadmap.md`; Neon (neon-think1) review of 2026-12-18 for Q1396 and Q1397

## Picks

1. **0.5.7 ships what is on `dev`** once the closures branch and the `Fs.entries` review fixes land: §18.1 callbacks and their review fixes, `p.value`, `File`, `Fs.entries` (POSIX and Windows), `std.regex` flags and Unicode classes, `List` queries, `Test.skip`, closures on owned `dyn` function types, and the landing and host tooling. The rest of the 0.5.7 column of plan 2026-12-16 moves to **0.5.8**: `bayan cc` phase A (spec 034), per-module C emission and the `.o` cache, the fiber-scheduled test runner, stage-0 `-O1`.
2. **Q1379, the C function-pointer type, goes into 0.5.8** (Lawh's Windows UI Automation needs it). BYN2890 stays until then.
3. **Q1397:** the owner delegated the call to the coordinator and Neon if both agree. Both agree: `p.value` reaches `T*` for the Bayān numbers with an exact C equivalent (`u8` … `u64`, `i8` … `i64`, `f32`, `f64`); `bool*` stays refused (BYN2003), and so does address-of.
4. **Q1396 closures limit:** same rule; both agree. A `dyn F` lent as a plain `F` is refused (BYN2022) when the callee's result or a `ref`/`out`/writable `dyn ref` parameter could hold a function value. Real borrow propagation waits until a consumer (Lawh, Midad) needs it. BYN2022 gets a help line pointing at the workaround.
5. **The other defaults in the 2026-12-17 digest stand.** A default is reopened only when there is a reason, or a reasonable ask from Lawh, Midad or another consumer; each reopening is reviewed with its consequences.
6. **Particles (prepositions):** the spec revision (`with`, `into`) and the `through:` lint go into **0.5.8**.
7. **Build process:** the digest's build plan is spread over 0.5.7–0.5.9, as much as fits:
   - 0.5.7: host `--jobs`, shared zig cache and disk prune (done); the ID allocator and the revert guard (done); the landing queue in the repo; fragment files for CHANGELOG and the progress log; removing CI's duplicate stage-1 build and pre-merge/pre-push repeats.
   - 0.5.8: plan 024 (CI speedups); regen only at landing as the one rule.
   - 0.5.9: the case cache, test-impact selection, splitting `bootstrap/bayan.c`.

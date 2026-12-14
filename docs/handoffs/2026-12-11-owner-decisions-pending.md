# Owner decisions pending (queued while away, from 2026-12-11 evening)
Status: open
Release: unscheduled (decisions only)
Sources: `docs/bayan-questions.md` (Q1379), `~/Developer/ikhbat.org/coordination.md` (Lawh breaks), `docs/handoffs/2026-12-11-2100-ccc-ffi-state-pointers.md`

Each entry: the question in plain language, an example, the picks with their cost, Neon's view, and what runs meanwhile.
Nothing here blocks other work; the conservative option is in place or the item is parked.

## 1. C function pointers as `@cLayout` fields (Q1379)

**Question.** Should a `@cLayout` struct be able to hold a real C function pointer, so COM/UIA vtables can be written in
Bayān? Today a function-typed field is laid out as Bayān's `{fn, env}` pair, which is the wrong C layout; it is now
refused as BYN2890 (branch `fix/clayout-fn-field`, gating).

**Meanwhile.** BYN2890 refusal (conservative). Lawh's vtables keep their C shim.

**Picks.**

| Pick | Example | Cost |
|---|---|---|
| (a) same spelling means a C pointer inside `@cLayout` | `(c_void*) -> c_ulong addRef` as a field | one type, two layouts; copying the field into a local needs a hidden adapter; aliases and `&v.addRef` break |
| (b) a separate C function-pointer type | `cfn (c_void*) -> c_ulong addRef` | new type in the language; must settle calling conventions (`stdcall` on 32-bit Windows), NULL, and what plain `(A) -> R` in `extern` params becomes |
| (c) keep the refusal, vtables in a C shim | `@exportC("uia_add_ref") c_ulong addRef(c_void* self)`, table built in C | Bayān/C glue per COM interface; no language change |

**Neon (neon-think2, 2026-12-11):** (c) now, (b) when Lawh's Windows UI Automation backend starts or a second C
library with callback tables shows up; reject (a). Adds: the refusal must also catch function types reached through
`type` aliases, nested `@cLayout` structs, fixed arrays and optionals (checking on the branch).

**Your call:** confirm (c) now, and whether (b) goes on the roadmap for Lawh's Windows backend.

## 2. Lawh breaks (b)–(d): program state, `@cLayout` pointers, output at C `exit()`

(a) fixed on dev a8d3f425de; Lawh verified it on that build. (e) was disproved: Lawh's 1020 tests, try/catch
included, pass on 18105cdc84.

Lawh (board, 2026-12-11): (b) or (c) blocks its P6 live-resize redraw, since a `drawRect:` IMP gets only `self` and
cannot reach the app's node tree. Design doc (ccc, merged on dev ea8835ab2b):
`docs/design/2026-12-11-ffi-state-and-pointers.md`.

**(d) output lost at C `exit()`: a bug, no decision.** `print` sits in the runtime's own 16 KiB buffer, which C `exit()`
never flushes. Fix in progress on `fix/rt-exit-flush` (an `atexit` flush that will not deadlock on the output lock).

### 2a. Where a C callback keeps program state (Lawh break (b))

**Question.** Both answers are already in the spec; which gets built first? Example: AppKit calls
`drawRect:(self, cmd, dirty)`, and the Bayān function must reach the app's `List<Node>`.

| Pick | Example | Cost |
|---|---|---|
| (a) §18.1 callback registry first (023 callback tasks 6–8; runtime part in progress) | C gets a generation-checked key; the callback turns it back into its `Owned<dyn I>` state | per-instance state with thread and re-entry checks; AppKit still needs the separate macOS ivar spec to store the key on the view |
| (b) §4.2 module storage first (027 T263–T265, T276, T251) | `@threadLocal var nodes: List<Node> = []` | one copy per thread, not per view; fixes today's `Atomic` compiler panic sooner |
| (c) both in parallel | — | two streams at once |

Not recommended by the doc or Neon: a plain module `var` behind `unsafe` (reopens §4.2 and breaks the sendable rules), or
a raw `Box.leak(v) -> c_void*` (reopens round 1 Q5 (a)).

**Neon (neon-think2, 2026-12-11): (a).** Module storage would push Lawh into keeping per-view state in globals. Changes
its mind only if the macOS ivar spec is weeks away and P6 blocks everything: then ship `@threadLocal` alone as a narrow
unblock. Flaw it found: the doc does not say the registry alone cannot unblock AppKit without that ivar spec.

**Meanwhile.** Lawh keeps a C-side table; P6 stays blocked.

**Update (ccc design doc, dev 5d7d70dc9c): `docs/design/2026-12-11-objc-instance-state.md`.** It closes Neon's flaw: with
(a), the key goes into an ivar (instance variable) added to the class before `objc_registerClassPair`. Example: Lawh
builds a `LawhView` class with one pointer-sized ivar, stores the view's key there, and `drawRect:` reads it back with
`object_getIvar`. No separate macOS spec is needed; what blocks Lawh P6 is 023 tasks 7–8 plus question 2a-1 below.
Associated objects only for classes Bayān did not build; a Bayān side table keyed by address is rejected (a freed
view's address gets reused). Neon (neon-think1): agrees, and it strengthens (a) for 2a. Three follow-up questions:

| # | Question | Conservative | Recommended (doc) | Neon |
|---|---|---|---|---|
| 2a-1 | An empty ivar (NULL) read as a key | (ii) read as `u64`, `bitcast` after a zero check | (i) allow `K?` in `extern` results and `out` params, NULL arrives as `null` | (i): typed, no raw bits; the doc is unsure (ii) even passes rule 2 |
| 2a-2 | Release a key when AppKit frees the view (`dealloc`) | (a) not now: bindings retain the view and call `UnregisterKey` | (a) | (a); `dealloc`'s thread is AppKit's choice, so a panic on a foreign thread is no fix |
| 2a-3 | A `@threadLocal` borrow live across a re-entrant `extern` call | treat the call like a suspend point (BYN6021) | (same), decided in 027 phase 2 | conservative; it affects any shared-state design, not only (c) |

Neon would change its mind on evidence that `object_getIvar` on a `^v` ivar misbehaves, or that views AppKit owns
(nibs, host windows) are Lawh's main case.

### 2b. Reading and writing through a `T*` to a `@cLayout` struct (Lawh break (c))

**Question.** Today `p` of type `State*` cannot be read, written or dereferenced (BYN2212); a `memcpy` workaround runs.

| Pick | Example | Cost |
|---|---|---|
| (a) `p.value` as a place, in `unsafe` only; `T*?` narrowed first | `unsafe because "…" { p.value.count += 1 }` | 1–2 tasks; FFI glue stays inside `unsafe` |
| (b) `out`/`ref T` at the boundary mapped to `T*` | `@exportC void f(ref State s)` | must pick a NULL form; C may keep the pointer past the call, so it is not safe |
| (c) `C.addressOf(ref x)` inside `unsafe`, valid for the call | `CFRunLoopObserverCreate(…, C.addressOf(ref ctx))` | address-of only; a new call-scoped region the checker must enforce |
| (a) now, (b) later as sugar | — | the doc's conservative pick |

**Neon (neon-think2, 2026-12-11): (a) alone; reject "(b) later".** `out T?` would make `?` mean a nullable pointer rather
than a nullable value, and a `ref` that C can keep is not safe. If structs passed by pointer turn out common, prefer (c).
Flaw it found: `[x].span.pointer` (the doc's address-of workaround) copies `x`, so C's writes do not reach the original.

**Meanwhile.** `memcpy` workaround (runs today).

**Decided (owner, 2026-12-13):** 2a (a), the §18.1 callback registry first, key kept in an AppKit ivar; 2a-1 (i), `K?`
in `extern` results and `out` params; 2a-2 (a), no `dealloc` release now; 2a-3, a `@threadLocal` borrow across a
re-entrant `extern` call is a suspend point (BYN6021); 2b (a), `p.value` through `T*` in `unsafe` only. Build order:
023 callback tasks 7–8 with `K?` extern results, then 2b.

## 3. Result cache: which runner system paths may the cache ignore (spec 020 R11)

**Why it matters.** `result-cache-nightly` has been red every night since 12-06, and CI never turned the cache on, so
CI still takes 77–187 min. Root cause (debug worker, run 48755513258 and earlier): the verifier fails on any read of a
system path not on a `volatile` row, and `scripts/selfhost/result-cache.tsv` has two (`/usr/bin/awk`, `/usr/bin/tail`).
On the GitHub runner, bash, libc and PATH lookups alone produce thousands of such reads. R11 says that list is "changed
only by a human", so the rows below wait for you.

Two other causes are being fixed without you: `Test.tempDir` writing into the checkout's `tmp/` (writer
`tempdir-scratch`), and two dev regressions nothing caught because `ci.yml` has not run on dev since 12-05 (stale
manifest golden from e5b6089c9f, missing `<sys/wait.h>` from e5b92b9e48; branch `fix/dev-nightly-regressions`).

**Paths seen (VOLATILE lines, nightly logs 12-10/12-11; volatile rows match a directory and everything under it):**

| Pick | Rows | What it excuses | Risk |
|---|---|---|---|
| (a) system dirs only | `/usr`, `/lib`, `/lib64`, `/lib32`, `/proc`, `/sys`, `/dev`, `/etc/ld.so.cache`, `/etc/ld.so.preload`, `/etc/nsswitch.conf`, `/etc/passwd`, `/etc/localtime`, `/etc/os-release`, `/etc/lsb-release`, `/etc/selinux/config`, `/etc/alternatives`, `/etc/env.d/gcc`, `/etc/gitconfig` | bash, libc, coreutils, git, `/usr/local/include` header probes | a changed system tool or header under `/usr/local` would not invalidate a cached pass; the runner image is pinned per CI run, the cache key already carries the OS version |
| (b) (a) + runner PATH dirs | (a) + `/snap/bin`, `/opt/pipx_bin`, `/opt/rh`, `/home/runner/.local/bin`, `/home/runner/.cargo/bin`, `/home/runner/.dotnet/tools`, `/home/runner/.config/composer`, `/usr/local/.ghcup/bin`, `/home/runner/work/_temp`, `/home/runner/.gitconfig`, `/home/runner/.config/git` | PATH lookups for `bash`/`sh` that miss, the step script, git's user config | as (a); these are lookups that find nothing or runner config |
| (c) (b) + the project-root walk | (b) + exact paths `/`, `/home`, `/home/runner`, `/home/runner/work`, `/home/runner/work/bayan` and their `package.byn` / `build.zig` | the driver looking for a project file above the checkout | a `package.byn` placed above the checkout would change results without invalidating; better fixed by stopping the walk at the repo root (one more task) |

Still failing after any pick: UNRESOLVED renameat/unlinkat on directory fds (a trace-parser gap) and UNDECLARED
`.git`/`tmp` probes; both are code fixes, not rows, and follow once the rows are in.

**Recommended:** (b), plus a task to stop the project-root walk at the checkout instead of (c).

**Your call:** (a) / (b) / (c) / (b) + root-walk task.

**Decided (owner, 2026-12-13): (a) + PATH strip + root-walk fix.** Done on `fix/result-cache-nightly-rows`: the 18 (a) rows in `scripts/selfhost/result-cache.tsv`; a `Strip PATH` step in the nightly's verify and record jobs (PATH = `/usr/local/bin:/usr/bin:/bin` + zig's dir) and `GIT_CONFIG_GLOBAL=/dev/null` for the traced part (`tools/selfhost/result-record.byn`), instead of (b)'s rows; the climb for a `package.byn` stops at the repository root in `format`, `fix` and single-file `check` (`depIsRepoRoot`), instead of (c)'s rows. Not covered: `build.zig` probes (zig's own climb, not the driver's), the UNRESOLVED renameat/unlinkat and UNDECLARED `.git`/`tmp` probes.

## 4. Borrows through `dyn ref` interface calls (Lawh ask, 2026-12-12)

A call through an interface method has no body, so the borrow checker assumes it may store the receiver or any argument
into every writable argument (`src/semantics/region2.byn:428`, `t41IsBroad` `:743`, ported from C#). Lawh hit it:
`ui.frame(through: app)` with `rows.bind(ref this, …)` leaves `ui` borrowing `app` (BYN3004 on the next change to `app`)
because `Ui` holds a `List<string>`. A generic `uiFrame<R>(ref Ui, through ref R)` compiles, since it checks the real
conformer. Lawh has that workaround; nothing blocks.

| Option | What changes | Cost |
|---|---|---|
| (a) keep as is | nothing; doc the rule in spec §9 and BYN3004's page | users reach for generics when a `dyn` call takes another `ref` |
| (b) union of every conformer's summary | whole-program: the call stores what any conformer of the interface stores | sound only while every conformer is in the build (true today; breaks with separately compiled packages or FFI conformers) |
| (c) declared "stores nothing" on the interface method | a new modifier, checked against every conformer | new syntax; Appendix A review |

**Recommended:** (a) now with the doc line; revisit (c) if a second consumer hits it.

**Your call:** (a) / (b) / (c).

## 5. Release a `StrBuf` at scope end (Q1380)

List/Map release landed (dev c55a83fa03). Midad's 4,000-frame peak fell from 188 MB to 46 MB; ~1.2 KB per frame
remains (~21 MB/hour typing), mostly `StrBuf` blocks and the other leftovers in Q1380. A `StrBuf` cannot be freed today
because `finish()`/`view` strings may outlive the buffer (`string f() { var b = StrBuf(); b.append("hi"); return b.finish() }`
is legal).

| Option | Effect | Cost |
|---|---|---|
| (a) `finish()` borrows the buffer local | release at scope end; the example becomes BYN3003 | callers copy or build into a caller's buffer; breaks existing code |
| (b) consuming `finish()` (`move this`) hands the block to the string | buffer frees only what it kept | needs the round-4 `move this` receiver (design draft §7) |
| (c) keep the leak | nothing | ~21 MB/hour in Midad |

**Recommended:** (b); (a) breaks working programs, (c) leaves long editor sessions growing.

**Your call:** (a) / (b) / (c).

## 6. Process changes Neon proposed (2026-12-12, `tmp/neon/process-1212.out`)

Already approved and in progress: golden shards across wp1 + bayan-test01 (+ wlt1), warm clones with a sha guard. The rest changes standing rules, so each is yours:

| # | Neon's change | Saves (Neon's estimate) | Conflicts with |
|---|---|---|---|
| 6a | One full remote run per 3–4 landings, `git bisect` on failure; per-landing selectors only | ~50% of suite time | full run per landing |
| 6b | Regenerate `bootstrap/bayan.c` per batch or release, not every landing | 15–25 min/landing | "bayan.c regen every land" (2026-11-05) |
| 6c | Stop splitting commits into source / test input / expected / bootstrap | merge-queue time | "compiler and tests apart" |
| 6d | Replace the end-of-session dev review with a review of each branch merged onto current dev at land time; plus a call-site check when a signature changes | avoids the 4,300-line review that hit its turn cap | review-nudge session-end review |
| 6e | Run `pre-push.sh` on bayan-test01 or wp1 instead of mb1 | 15–25 min of mb1 per landing | none (process only) |
| 6f | Release dry run on an RC branch before every tag; `laws` full tier nightly, not on the release path | 40–120 min/release | release gates (laws full tier on tag) |

**Recommended:** 6e and 6f yes; 6a yes once sharding is measured; 6d yes with a ≤1,000-line cap per review; 6b and 6c no (they protect bisectability and the seed).

**Answered 2026-12-12:** 6a, 6d (≤1,000 lines per review), 6e, 6f yes (rows where Claude and Neon agree). 6b and 6c open: owner asked for the trade-offs first (time saved, what each protects).

Measured 2026-12-12: one `bayan.c` regeneration (stage 1, emit, bootstrap-check, emit hashes) takes 89 s on mb1 with
stage 0 cached, about 3.5 min cold. 6b would save that per landing; Neon's 15–25 min included pre-push, which 6e moves.

**Answered 2026-12-12 (2):** 6c **no**: keep the source / test input / expected / bootstrap split. Laws CI: full tier
runs nightly and on the release dry run; a tag push reuses the dry run's green result by tree hash instead of rerunning it
(dev 99d979e7da, `scripts/ci/laws-green-for-tree.sh`). A tag whose tree differs from the dry run's needs a new dry run.

**Answered 2026-12-12 (3):** 6b: "whichever takes less time without sacrificing quality" → regenerate `bayan.c` once per
landing batch (with the 6a batch full run, `bootstrap-check` before it), not per landing. Exception: a landing whose `src/`
starts using a language feature the current seed cannot compile regenerates at that landing (a stale seed must always
build `src/`). Release trees regenerate as before. L22: lands right after the 0.5.3 tag, no further delay.

Neon also suggested deleting ~60 stale cloud branches: branch deletes stay yours (cleanup script).

## 7. Calls into an `os:`-gated extern block on another OS (Lawh P3, 2026-12-12)

`@link(framework: "AppKit", os: .macos)` (in v0.5.2) drops only the link flag off macOS. The extern functions and the
Bayān code calling them still compile, so Lawh's `bayan build demo/window/main.byn --target linux-x64` fails in ld.lld
with undefined symbols (`CFRetain`, `CGBitmapContextCreate`, …; lawh `feat/p3-ffi-platform` 7c6ab83). Lawh's 12-11 ask
also wanted "calls into the block become a compile error or a trap off that OS"; that half was not built.

| Pick | What happens on Linux | Unblocks Lawh now | Cost |
|---|---|---|---|
| (a) trapping stubs | links; calling `CFRetain` traps "linked only for macos" | yes | small emitter change, 0.5.4; a run-time failure where Bayān prefers compile-time |
| (b) compile error at the call | `NativeHost.fontHandle` reports a BYN error | no, until `comptime if` (031) lets Lawh gate callers | waits on L22 then 031 |
| (c) nothing now | Lawh moves the AppKit host into a module only the macOS entry imports | yes, if Lawh's module graph allows the split | Lawh work |
| (d) (a) now, warning later | as (a), plus a warning once 031 lands | yes | as (a) |

**Neon (neon-think1):** (c) now, then (b) with spec 031; (a)/(d) set a run-time-trap precedent that is hard to undo, and
not on release day. **Claude:** agrees, provided Lawh can split the host; if the split is invasive, (a) as a 0.5.4 patch.
0.5.3 ships without it either way.

**Answered 2026-12-12:** (c): the owner told Lawh to split its macOS host now; (b) with spec 031 later.

## Answered 2026-12-11

- PR #17 golden bound: (a) 15 MB + 2 KB per case, capped at 24 MB.
- `core.bare`: set to false on the main checkout (done).
- "the current pr also has some things that are broken": the cancelled release dry run on PR #17; the CI changes (compile once per OS, nightly fix + alert, PR result cache, unchain + local preflight) follow.

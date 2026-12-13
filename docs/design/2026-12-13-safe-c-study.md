# Safe C study (2026-12-13)

Snapshot: 2026-12-13; not maintained. Asked by the owner: what Bayān can take from Safe C, what to avoid. Status: proposals; each item needs an owner pick.

Source: https://github.com/safe-c-project/safe-c at df7690606 (read only, nothing built or run). Audit worker report; SC = safe-c repo paths, B = Bayān paths.

## Ranked shortlist (top 5)

1. **Necessity tests for each rule (S/M; docs/laws, §9.3-9.4, L006/L074).** For every checker rule, add a test that switches the rule off and shows an accepted program that then reaches use-after-free, a double free or a data race. Safe C's Lean `need_*` counterexamples do this (SC safe-c-lean/README.md:97-104). Bayān's `safety-mutate.sh` changes programs, not rules.
2. **Juliet/CWE benchmark (M; scripts/hardening, §9.7, §17, §18).** Port a slice of Juliet to Bayān. Each bad case must be rejected or trapped, each good case must be accepted. Publish the caught counts and the false-rejection counts per CWE, as SC safe-c-docs/results.md:19-42 does.
3. **Contract words for `extern c` (M; §18:2647-2681).** Add a small vocabulary for C library contracts: owner out-parameters (`_Empties`), pairing an allocator with its free function, `_Until_next_call`, `_Static`, and a default of "borrow of the first pointer argument". Only contracts in marked files would be believed (SC safe-c-docs/types.md:30-33,72-83,93-99).
4. **Kill-switch audit of checker exemptions (S; §4.4:731-741, §9.4 rule 9:1534-1537).** Disable each exemption one at a time, run the corpus, and record KEEP, SHRINK or REMOVE (SC safe-c-docs/exemptions.md:54-57). Also adopt the request policy "no new rule or exemption on request; rewrite the code" (SC trust-model.md:31-52).
5. **Static check that every owner is dropped, plus a law (M; §9.3, docs/memory-leaks.md:99,136-155).** Safe C proves, at compile time, that every owner is freed or returned on every path (SC safe-c-lean/COVERAGE-2026-11-30.md:37-41). Running the same reachability check on Bayān's generated drops would catch the StrBuf, Result-payload and Owned<T> gaps before LSan does, and would push the ratchet to zero.

---

## 1. What Safe C is

Paths are relative to `/Users/sy/Developer/remote/safe-c` (SC) and to the Bayān worktree (B). Upstream LLVM is ignored. Head is df7690606 (2026-12-13), a depth-50 clone. I only read the repo; nothing in it was built or run.

**Threat model and mechanism**
- It is a clang fork with a per-file `-fsafe-c` flag. The ABI is unchanged and the annotations from `safec.h` are no-ops elsewhere (SC safe-c-docs/overview.md:7; README.md:27-31).
- The goal, verbatim: "if safecc compiles it, it is as safe as Rust" (README.md:18).
- There is a checker-only mode, `-fsyntax-only`. It loses the runtime traps (README.md:31; status.md:39-43).
- Allowlist design: every statement, expression, cast, attribute and pragma kind is on a list, and anything unlisted is an error (rules.md:29-34). The generated lists have 72 statement/expression kinds, 33 casts and 114 error messages, each with a "what to write" fix (rules.md:119-252).
- Implementation:
  - Sema: clang/lib/Sema/SemaSafeC.cpp (3,101 lines) and SemaSafeCTags.cpp.
  - Null dataflow: clang/lib/Analysis/NullabilitySafety.cpp (4,565 lines), intraprocedural CFG (NULLSAFE.md:5-7; PERFORMANCE.md:6-8).
  - Ownership on ClangIR: clang/lib/CIR/FrontendAction/SafeCOwnership.cpp (4,211 lines).
  - The driver rejects flags that weaken the checks, except `-mllvm -safe-c-ownership=false` (Driver/ToolChains/Clang.cpp:8390-8405; protection.md:17).

**Guarantees**

| Class | Guarantee | Cite |
|---|---|---|
| Null | Static, flow-sensitive. A read of a nonnull slot that was never set traps unconditionally ("an optimizer that drops the check brings the hole back"). | rules.md:51; safe-c-lean/README.md:117-119 |
| Bounds | Runtime trap via `__counted_by` (Apple -fbounds-safety). Not static. | README.md:27-31 |
| Lifetime (UAF, double free) | Static: `_Owned`/`_Take`/`_Empties`. "A borrow is never stored", so there are no lifetimes in types. A returned borrow comes from the first borrowed parameter. | rules.md:66-89; core-subset.md:7-8 |
| Init | Locals must be definitely initialised; the heap is zeroed. | rules.md:50; overview.md:199-214 |
| Races | Only `_Guarded_by` data is covered. Globals must be TLS, atomic, guarded, const or `__unsafe`; spawn moves the owner; `_Send`; a signal handler may only call write/_exit. | rules.md:102-115; protection.md:16 |
| Integer | Signed overflow wraps (not trapped); div0 and shifts trap. Signed-overflow trapping is deferred. | protection.md:15; later.md:17 |
| Casts/unions | Pointers are banned in unions except through `_Tagged_by`/`_When`. | rules.md:57-60 |

**Escape hatches and trust**
- An `__unsafe {}` block lifts every rule except ownership. A function-level `__unsafe` lifts ownership too.
- An `__unsafe` function whose body would pass the checks is itself an error (rules.md:11-27).
- Types files (`#pragma clang safe_c types`) are trusted. Only headers marked with the pragma are believed; this was a hole found in round five (types.md:93-99).

**What it does not guarantee**
- Trusted code and types files.
- The gap between the compiler and the model ("rules proved, compiler tested": overview.md:11).
- Shared mutable structures: back pointers need `_Unchecked` (results.md:90-103).
- No Arc or shared owners.
- Pairing a count and a pointer with their lock is not checked.
- Condvars and detached threads (THREADS.md:207-236).
- Deadlocks.
- glibc headers are unannotated; macOS is primary (overview.md:199-214).
- The status line is "ready to try, not yet used in production", and nobody outside the project ships it (status.md:9-10,15-18).

**Measured results**
- **Juliet.** 8,330 of 11,522 cases run strict, and 3,192 do not build after porting (overview.md:216-228).
  - Null, double free and UAF: 645/645 caught at compile time.
  - Bounds and div0: 7,371/7,371 caught at runtime.
  - By CWE: 476:180, 690:330, 415:70, 416:65 all compile time; 121: 62 compile + 2,975 trap; 369: 296 trap, 36 float, 112 need input (results.md:19-42).
  - Porting needed 11,904 `_Owned _Nullable` annotations and 9,967 ALLOCA→array rewrites (results.md:44-88).
  - The null pillar rose from 82% to 97.8% in one night of fixes (juliet.md:51-77).
- **Magma CVEs.** UAF 4/4 at compile time; OOB, null, type confusion and div0 17/17, of which 3 at compile time and 14 at runtime (overview.md:110-120).
- **Lean.** 46 rules are proved in small models; 39 of 46 rows are covered (COVERAGE-2026-11-30.md:3).
  - No `sorry`, and the only axioms are propext, Classical.choice and Quot.sound (safe-c-lean/README.md:12-13).
  - The models are separate, not composed, and leave out casts between layouts, function pointers and variadics. Each model found a compiler hole (results.md:105-114).
- **Red team and fuzzing.**
  - 20 blind AI rounds. Root causes per round went 34, 32, 33, 19, then 1, 1, 3, 1; round nine found 0 in 196 programs.
  - Threads: 11 rounds, 7-26 races each, 17 in the last round, "not falling yet".
  - Fuzzing 20,000 programs: 3,169 were accepted and none had a memory error; 13,215 were rejected and had an error; 3,616 were rejected but had none (false rejections) (overview.md:199-214).
- **Performance.** 0-7% run time on programs; ported libraries run at 0.58x-1.28x (overview.md:199-214).
- **Ports.**
  - With ownership: jsmn, inih, parson, puff, cJSON. Without: lz4, zlib (overview.md:213).
  - jsmn: 471 lines, 4 signatures changed.
  - cJSON: 3,512 lines, about 500 changed; `__unsafe` uses went from 9 to 12, 4 of them for a back pointer (results.md:120-130).
- **Census of unmodified code.** Errors per kLOC run from 133 (openzl) to 17 (zlib) (census/RESULTS.md:3-35).
- **Usability.** Of 70 programs, 28 compiled on the first try and 9 needed `__unsafe` (usability-2026-11-30/README.md:3-16).
- **Adoption.** None outside the project (status.md:15-18).

## 2. What Bayān can take

**Lean proofs vs Bayān laws**
- (a) Safe C writes one small Lean model per rule, with a soundness theorem plus `need_*` counterexamples showing each conjunct is necessary (safe-c-lean/README.md:77-104). The models found real compiler holes: the drop cleanup accepting `p = &a` (DROP.md:83-100), and narrowing across calls (README.md:106-156).
- (b) Bayān's laws are claims backed by tests (B docs/laws/README.md:5-10,61-65). Appendix A rules out `ensures` (B docs/bayan-spec.md:3356) and `bayan verify` is deferred (:3399). There is no Lean, Juliet or CWE mention anywhere in B docs/ or scripts/ (Grep: 0 matches).
- (c) Take the necessity idea first, not Lean. Add a law kind "necessity": for each guard row in L006, L074 and L059-L065, include a program that is accepted only when that rule is off and then fails under ASan, LSan or TSan. It could run through a checker flag that disables one rule at a time in test builds.
  - Lean is optional later: one small model of §9.4 rules 1-10 (:1522-1538) would be the proof artifact for L074, not a language feature.
- (d) Necessity tests: S/M. Lean: L, needs a new skill, and models drift from the compiler (Safe C admits the models are not composed: results.md:105-114).

**Juliet/CWE as a benchmark**
- (a) See the Juliet figures in section 1 (results.md:19-42, overview.md:216-228). Safe C also reports false rejections from fuzzing (overview.md:199-214).
- (b) Bayān has guard laws and hardening scripts (scripts/hardening/sanitize.sh, filc.sh, fuzz.sh, safety-mutate.sh, must-reject-index.sh) but no external, recognised benchmark.
- (c) Hand-port, or generate, Bayān versions of the CWE families that apply: 476/690 (optional, T*), 415/416 (unique/move), 121/122/124/126/127 (bounds §9.7:1556), 190/191 (overflow §17:2639, where Bayān is stronger than Safe C), 369, and 362/366 (§13). Each port gets a bad/good pair, scored as compile-time rejection, trap, or miss. Also run the emitted C of the good cases under filc.sh and sanitize.sh.
- (d) M. The risk is porting bias, since translating bad cases into Bayān can remove the bug. Count the cases that cannot be expressed separately, as Safe C counts its 3,192 that don't build.

**Trust model and exemption accounting vs `unsafe`/extern**
- (a) An `__unsafe` that would pass anyway is an error (rules.md:11-27). Every exemption has been measured with a kill switch, giving 5 REMOVE, 1 SHRINK, 16 KEEP; 4 of them had past holes (exemptions.md:54-57). The policy refuses new rules or exemptions on request (trust-model.md:31-52). The escape hatch must stay at or below 5% of trusted lines (core-subset.md:121-128).
- (b) Bayān requires `because` on every bypass and has `bayan audit` with BYN8001 (B §4.4:731-741, Appendix A :3362) and `bayan audit --sendable` (:1924). I found no rule that a needless `unsafe` is an error. I did not verify that by grepping for a diagnostic, only the spec text.
- (c) Three pieces:
  1. A warning or error when an `unsafe because` block contains nothing that needs it.
  2. A one-time audit that turns off each checker exemption (rule 9 exceptions :1534-1537, any carve-outs in L074) and runs the corpus.
  3. A published trusted-line ratio from `bayan audit`.
- (d) S. The only risk is churn from the needless-unsafe diagnostic.

**Null safety and out-parameter rules vs Bayān FFI**
- (a) Out parameters: the owner out-param rule (rules.md:72) and `_Empties` (types.md:30-33).
- (a) Function and link contracts:
  - Pairing an allocator with its free, e.g. `malloc(av_frame_free,1)` (types.md:30-33).
  - The default contract is "frees nothing, keeps nothing, returns borrow of first pointer arg" (types.md:72-83).
  - A function pointer carries its promises (rules.md:87).
  - Two files that disagree on annotations are caught at link time; the Lean CoreLink model shows that disagreement gives a double free (rules.md:95-96; COVERAGE:92-100).
- (a) Null: the nonnull trap is unconditional (lean README:117-119).
- (b) Bayān matches on null: `T*` is non-null and NULL traps in every mode, `T*?` is nullable (B §18:2668), and there are `out T*` parameters (:2652). It has no ownership or lifetime contract on extern results. Pointers live only in extern, @exportC, @cLayout, or a private field of `struct unique` with dispose (:2670), and every extern call needs `unsafe` (:2675).
- (c) Add an optional contract per extern function: `returns owned by <free fn>`, `out owned`, `borrows arg n`, `valid until next call`, `static`. The compiler would wrap owned results in a `unique` with that dispose, so callers would need no `unsafe` when the contract file is in a marked, audited package. Keep the rule that NULL into `T*` traps in every mode; Safe C's lesson is never to let the optimizer drop it.
  - For @exportC and .sharedLib headers, write the matching nullability into the emitted header and check that the header and Bayān's view of it agree.
- (d) M. Trusted contract files become a new trusted base, so they need the "only marked files believed" rule (types.md:93-99).

**Thread rules vs scope/spawn/Sendable**
- (a) Safe C:
  - Rules: guarded data, globals TLS/atomic/guarded/const, spawn moves the owner, `_Send`, signal handlers only write/_exit (rules.md:102-115).
  - Proof: `thread_sound` over every schedule (THREADS.md:46-60), plus five trusted thread.h functions proved against a pthread model (THREADIMPL.md:3-9).
  - Results: still 17 races in the last red-team round (overview.md:199-214).
- (b) Bayān's model is already stronger:
  - Structured scope/spawn (§13.2:1818-1847) and derived ISendable/IShareable with a single `@sendable because` override (§13.9:1898-1926, A:3355).
  - Mutex, no guard held across suspend, deadlock not detected (§13.10:1928-1963,1948).
  - Laws L059-L065 cover it.
- (c) Take two things:
  1. The "trusted primitive proved against an OS model" step, for the runtime's Mutex and fiber code (as with THREADIMPL).
  2. Safe C's own lock-order checker; how much it covers is unverified. Safe C has one (rules.md:102-115), while Bayān leaves opposite lock orders undetected (:1948).
  - Signal handlers are not covered in §13 as far as I read (unverified).
- (d) Lock order: M. Runtime proof: L.

**Error-pointer and tagged-union rules**
- (a) `_Tagged_by`/`_When` are implemented and proved (`tag_sound`, TAGGED.md:32-43). `_Err_or` is design only: there is a Lean model with `isErrKeepsNull`, i.e. IS_ERR(NULL) is false (ERRPTR.md:37-39,80-89), but Grep finds no `_Err_or` in the clang sources, so it is unimplemented (inferred from grep absence).
- (b) Bayān unions are safe sum types (§3.12:409) and Result is native (§3.8:339), so it needs neither feature.
- (c) If Bayān ever binds Linux-style ERR_PTR APIs, map the contract to `Result<T*?, c_int>` and keep NULL distinct from the error range.
- (d) S, and only on demand.

**Drop rules vs Bayān leak work**
- (a) Safe C's leak rule is static (an owner must be freed or returned), stated as reachability (COVERAGE:37-41). Its `_Drop(node_free)` experiment caught nothing on parson and cJSON and was shelved (later.md:19). `_Drop_free` is not in the compiler (grep).
- (b) Bayān's leaks come from gaps in the drops it generates: StrBuf (Q1380), Owned<T>, Result or error values holding a list, unbound switch move parts, loop-condition call results, nested scope locals (B docs/memory-leaks.md:99). The LSan ratchet only goes down (:136-155).
- (c) Add an internal check in the emitter or IR: every owning temporary or local reaches exactly one drop on every path (the Safe C reachability statement). Back it with a law whose generator produces owning values in each listed position, run under LSan expecting zero. Each fixed category becomes a necessity test.
- (d) M. The main risk is double drops if the check and the emitter disagree; L008's ASan runtime checker covers that.

## 3. What to avoid

- **Annotation burden.**
  - cJSON needed about 500 changed lines (results.md:120-130).
  - Juliet needed tens of thousands of annotations and rewrites (results.md:44-88).
  - Unmodified code produces 17-133 errors per kLOC (census/RESULTS.md:3-35).
  - Usability: 9 of 70 programs needed `__unsafe` (usability README:3-16).
  - Bayān's contract vocabulary (item 3) must stay optional, with defaults.
- **No stored borrows.** "A borrow is never stored" (core-subset.md:7-8) forces back pointers into `_Unchecked`. The variety gate passed at most 1 of 4 codebases, and the missing idea was shared mutable state (core-subset.md:130-144). Bayān's §9.4 rule 8 (a stored borrow binds the struct, :1531-1533) already goes further; don't regress toward Safe C's limit.
- **Contracts that are too indirect.** Safe C dropped rule 10, "ownership on success", as too indirect (core-subset.md:184-188). Avoid conditional-ownership contracts in Bayān extern contracts.
- **Drop annotations.** `_Drop` was tried and abandoned (later.md:19). Bayān's drops are automatic, which is the right side of this.
- **Wrapping integers.** Safe C wraps signed overflow and lists trapping as "for flight code, the one to want" (protection.md:15; later.md:17). Bayān traps in every mode (§17:2639). Keep that; it is an advantage.
- **Same-model self-attack.** Red-teaming with agents built on the same model is flagged as a weakness (core-subset.md:164-165). If Bayān copies the blind rounds, vary the attacker.
- **Overclaiming.** "As safe as Rust" (README.md:18) sits beside thread rounds that are still finding races (overview.md:199-214). Bayān's wording should keep the form "law X, proved by tests Y".
- **Platform-only coverage.** Annotations cover macOS headers, not glibc (overview.md:199-214).
- **Appendix A conflicts.**
  - Lean contracts as a language feature would conflict with "no `ensures`" (A:3356); keep any proofs outside the language.
  - An exemption list would conflict with "`because` on every bypass" (A:3362) unless each exemption carries a reason.
- **Open or abandoned Safe C items.**
  - Open: `?:` on pointers, owners in unions, Rust lifetimes (rejected as "would stop it reading as C", later.md:11), threads returning owners, condvars (later.md:12), implicit narrowing (later.md:16), hole 7 (narrowing across calls) still open (review-2026-11-23.md:16).
  - Lean gaps: 7 rows uncovered (COVERAGE:206-216).

## 4. Anything else

**Interop**
- **Checking Bayān's emitted C.** Running Bayān's emitted C through `safecc -fsyntax-only` would most likely produce mass rejections, because the runtime uses raw pointers (inferred, not verified). The useful target is narrower: the extern shims and the .sharedLib headers.
- **Annotated headers.** Emitting `_Nullable` and `__counted_by` annotations into the generated .sharedLib header (§18:2678) would let Safe C callers check calls into Bayān libraries. Those two annotations are also native to clang and Apple, so the header stays useful to non-Safe-C compilers (status.md:54-60).
- **Importing Safe C types files.** Safe C ships types files for 31 libraries. Whether they could be converted into Bayān extern contracts is unverified, and their parse format is not checked.
- **Fil-C.** Bayān already runs Fil-C (scripts/hardening/filc.sh). Fil-C excludes extern-c cases, so a Safe C pass on the shims would fill that exact gap.

**Wording and docs to borrow**
- An error catalogue where every message includes "what to write" (rules.md:119-252).
- A per-problem protection table that states plainly what is not covered (protection.md:9-23).
- A Limits table with numbers (overview.md:199-214).
- Fuzz results reported as accepted with no bug / rejected with a bug / false rejections.

**Positioning threat**
- Safe C is marketed as compile-time-checked memory-safe C that is "as safe as Rust", backed by Juliet, Magma and Lean evidence pages, with the same ABI and adoption one file at a time.
- It competes directly for "safe systems code that ends up as C".
- Its weak points:
  - No production users.
  - Signed overflow wraps.
  - Bounds are runtime-only.
  - Shared mutable state and back pointers are unsolved.
- Bayān's answers already exist on paper: overflow traps (§17), structured concurrency (§13), stored borrows (§9.4 rule 8). What Bayān lacks is the external benchmark numbers, which is why the Juliet item ranks second.

**Notes**
- Safe C's last 50 commits are mostly docs and Safe C++ work (e.g. 9888b9c29, 6666b6fa3). Its C side looks stable at this head.

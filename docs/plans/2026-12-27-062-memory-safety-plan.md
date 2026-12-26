# Plan: systematic memory safety

Status: proposed; waits for the owner's answers in "Owner decides"
Release: unscheduled (proposed: stage 0 in 0.5.9, though its items 0.3 and 0.4 may come later; stages 1 to 3 in 0.6; stages 4 to 6 after a go/no-go)
Sources: owner request 2026-12-27; Neon's design study of 2026-12-26 (`ask-202612261619-rt0i`, checked against `dev` at 4093e2e04c); `docs/bayan-guarantees.md`; `docs/bayan-spec.md` §9.3, §9.4; plans 058 and 061; spec 033; decision 037; Q66, Q78, Q1381, Q1399, Q1412, Q1439 to Q1441, Q1444

**In short.** The compiler decides "is this borrow safe?" and "who frees this?" in separate walks over the syntax-shaped tree, and each walk needs a case for every shape. Fix the hole below now, build a generated test matrix first, then move the checks onto one small control-flow IR that refuses what it cannot follow. Replace the old checks only when the matrix shows the new ones are better.

## A use-after-free found while checking the study (Q1444)

Both 0.5.8 and 0.5.9-dev accept this program, and with both AddressSanitizer reports a heap-use-after-free at the `print`:

```bayan
void keep(Span<ReadOnlySpan<i64>> into, with ReadOnlySpan<i64> v) {
    into[0] = v
}
void main() {
    let List<i64> a = [1, 2, 3]
    var List<ReadOnlySpan<i64>> held = [a.span]
    {
        let List<i64> b = [4, 5, 6]
        keep(held.mutableSpan(), with: b.span)
    }
    print($"{held[0][0]}")      // reads b's freed items
}
```

| Shape of `keep` | Today |
|---|---|
| `ref List<...> into`, `into[0] = v` | refused (BYN3002), correct |
| `Span<...> into`, `into[0] = v`, or the same through a local `let s = into` | **accepted, use after free** |
| `ref List<...>? into`, `if into is not null { into[0] = v }` | **accepted, use after free** |
| either store written in `main`, without the call | refused, correct |

Causes, from reading the code: `t41IsTarget` (`src/semantics/region.byn:522`) counts only `ref`, `out` and writable `dyn ref` parameters as places a function can store into, so a `Span` passed by value is not summarized; `storeRoot` (`src/semantics/region2.byn:3440`) returns "no root" for a narrowed optional, and the store is then left out of the summary. This is the root cause below in miniature.

## Root cause

1. **Two analyses, no shared facts.** `ownership.byn` tracks moves and `region*.byn` tracks borrows. The emitter then decides releases again (`lowerdrop.byn`, 2,901 lines) with its own "may the call keep this?" proof (`lowerkeep.byn`). When they disagree, the result is a use after free or a leak.
2. **No single "place".** A borrowed or changed place is a root local in one table, a path in another, a span's origin in a third. `x`, `x.f`, `x[i]`, narrowed `x`, `this.f` and a pattern's binding each need code in each rule, so a fix covers one shape and leaves its neighbors.
3. **Not understood often means "nothing happens".** `argPath`, `storeRoot` and the store summaries answer "none" for a shape they do not know, and many callers read that as "safe".
4. **Order is judged by source position.** Borrow conflicts compare text offsets, with added rules for loops, `defer`, `break` and merging branches. There is no control-flow graph and no real liveness.

### The study's claims, checked

Checked by reading the code at 4093e2e04c. The store-summary row was also run: small programs, compiled with 0.5.8 and a 0.5.9-dev compiler and run under ASan. The study's time estimates were not checked.

| Claim | Verdict |
|---|---|
| Separate walks with different models of place, borrow and move | **Right.** The emitter reads none of `ownership.byn`'s move states, only two shape helpers (`t24IsPlace`, `t24IsCapture`) |
| Unhandled kinds fall into a silent `default:`, which is how new features slip past | **Overstated.** Of the 79 kinds in `BoundKind`, `children()` omits 22, almost all leaves; the two statement walkers omit only leaf statements, and the expression defaults visit all children. The holes are kinds that are handled but only for some shapes. Some defaults are cautious (`region.byn:876`, `:1354`) |
| Summaries are fail-open | **Right for stores, proven above. Wrong for returns:** a function with no body, or a builtin not on the "fresh" list, is taken to borrow every argument (`region2.byn:410-425`). Functions with no body are cautious for stores too |
| `lowerkeep.byn` shows the fail-open problem | **Half right.** Its comment describes the checker's summaries. The file itself is fail-closed: no proof means a leak, not a use after free |
| No control flow or fixed point in the borrow check | **Overstated.** Loops do run to a fixed point (`iterateRegions`), and `checkMutations` models branches, loops and jumps by hand. A graph and liveness are missing |
| Drop lowering ignores move state, so double frees follow | **First half right, second overstated.** A `move` clears the source at run time, so a later release finds it empty. That does the job of a drop flag. The real exposure is releasing something still *borrowed* |
| Task loans that last until the scope ends close Q1439 "with zero special cases" | **Wrong.** It needs a rule for which tasks run in parallel, a "reaches another thread" fact through calls, and a way to tell `rows[0]` from `rows[1]` |
| `StrBuf` is outside `ownsHeap` | **Wrong.** It is included (Q1380); the gap is a *viewed* `StrBuf`. `string` and error payloads are outside, as stated |
| `callBorrow` runs many separate rule loops, so a fix to one does not reach the others | **Right**, and the best argument for one `Place` |
| Close Q1439 before 0.6 by refusing two writable views of one root across tasks | **Not advised.** It refuses safe code (`rows[0]` and `rows[1]` to two tasks) and goes against the owner's decision of 2026-12-26 to fix it in 0.6 |
| Make the debug owner table a release gate (Q66) | **Later.** It finds compiler bugs that ASan already catches in the matrix, and risks false panics |
| Turn the ownership verifier on in `bayan test`; freeze the gap list | **Half done.** Golden runs set `BAYAN_VERIFY_OWNERSHIP=1` (`scripts/test.sh:182`); the `src/` and `lib/` test blocks run without it, and so does a user's `bayan test`. Item 1.1 below turns it on for ours. The shell gap list, `leak-shape-gaps.tsv`, already has no rows |

## Two separate problems

- **Use after free, double free, data race:** memory corruption. When unsure, the compiler must *refuse the program* or *not free*. One accepted case blocks a release.
- **Leak:** wasted memory, bounded by `BAYAN_MAX_MEMORY`. When unsure, leaking is the correct answer. Leaks are measured and reduced, and never fixed by loosening a safety rule.

They also interact: **a leak can hide a use after free.** Storing `b.view` of a `StrBuf` through the narrowed-optional shape above is accepted and runs clean, most likely because a viewed `StrBuf` is never freed (Q1380). So the borrow check comes before the leak work, and every leak fix reruns the matrix.

## Target design

One lowered IR per function: basic blocks, about a dozen statement kinds, and one `Place` (a root plus steps: field, item, payload, view target). `if`, `switch`, `for`, `try`, `defer` and narrowing become blocks and edges.

- **One move and borrow check** on that graph, using liveness. A loan ends when nothing that holds it can be used again; a task's loan ends at its join or its scope's end.
- **Refuse by default.** Lowering lists every bound kind with no catch-all; a missing one is an internal compiler error. Every builtin states what it reads, changes, keeps and returns. A function that cannot be summarized is taken to keep and change all it can reach.
- **Drops from the same facts.** The same move and loan results place every release, temporaries included.
- **The emitter follows the IR's drop points.** Otherwise we would check one program and compile another.

`src/sabk/sir` is not this IR: it sits after layout, where places and borrows are gone.

### Alternatives

| Option | For | Against |
|---|---|---|
| A. Keep fixing shapes as found | No new design | The next review finds the next shape. No end point |
| B. Matrix plus hardening in place: one `Place`, unknown means refuse | Cheap; improves 0.6 whatever comes next | Still ordered by source position; drops still separate |
| C. The study's plan: full IR, moves, then drops, then borrows | Reaches the target | Changes generated code (the riskiest part) *before* the borrow facts it relies on are sound |
| **D. B first, then the IR in shadow mode; borrows before drops; a decision point before each switch** | Each stage has value alone; the matrix gives proof to continue or stop | Two checkers in the tree for a while |

**Recommendation: D.** Deleting `lowerkeep.byn` needs a trusted answer to "may this call keep its argument?", which is a borrow fact, so borrows come before drops. If stages 1 and 2 bring new findings close to zero, the owner can stop there with little wasted: the matrix, `Place` and builtin table are all inputs to the IR.

## Stages

Each stage ships alone. The study estimates 12 to 18 weeks for its version, without a basis; this plan gives sizes only, to be re-estimated after stage 3.

### Stage 0: before 0.6

| Id | Item | Done when |
|---|---|---|
| 0.1 | Fix the use after free above: by-value writable spans are store targets, narrowing keeps its root, and a store whose target is unknown counts as a store into every parameter that could hold it | The shapes above are `diag/` cases with accepted controls; `src/`, `lib/`, Lawh, Midad and Dalil still build, or each new error is judged correct |
| 0.2 | First matrix (stage 1's generator, small): callee stores and returns, narrowed values, views, `this` | It finds 0.1's hole on the unfixed compiler; every other use after free it finds is fixed or shown to the owner |
| 0.3 | A test that fails when a new `BoundKind` is missing from the walkers | Adding a dummy kind fails it. Not the study's ban on `default:`; there are 62 in these passes, most over other enums |
| 0.4 | Run the existing `tools/fuzz/owner-fuzz.byn` and `region-gen.byn` with fixed seeds in the release gate; no gate runs a campaign of either today | A seeded run is a named gate in `docs/RELEASING.md` |

Risk: low to medium. **Breakage:** programs with these shapes stop compiling; a cautious rule may refuse some safe ones.

### Stage 1: the shape matrix as a release gate (0.6, first)

Generate programs from a table: *what is held* (list, span, string view, `Owned`, closure, task) × *where* (local, field, optional, tuple, union, list item, map value, `this`) × *how it gets there* (direct, call, method, two calls, pattern, `catch`) × *control flow* (straight, branch, loop, `defer`, early exit, `scope`, `.compute`) × *what ends it* (scope end, assign, move, append, clear). Take the full product of the first three for stores and returns, and pairs for the rest.

- Each unsafe program has a **safe twin** that differs only in lifetime. Unsafe accepted = hole. Twin refused = false rejection. Both are counted.
- Accepted programs run under ASan, and task programs under TSan. Because a leak can hide a bug, the expected answer comes from the table, not only from the sanitizer.
- **Item 1.1:** `scripts/test.sh` and the Linux host runs also set `BAYAN_VERIFY_OWNERSHIP=1` for the `src/` and `lib/` test blocks. A user's `bayan test` gets it once the verifier's allowlist is empty (plan 061, wave 2), so that a known gap never fails a user's build.
- Extend the existing generators instead of adding a third. Run it on the Linux hosts; a sample on each PR, all of it nightly and before a release.

**Accept when:** the unsafe programs in every use-after-free fix since 0.5.8 are cells of the table; putting back three of those bugs makes it fail; zero unsafe programs are accepted, apart from exceptions the owner has named one by one (decision 4), a list that may only shrink; item 1.1 is on and passes; the false-rejection count is recorded and may only fall.
Risk: low. A wrong expected answer costs triage time. **Breakage:** none by itself.

### Stage 2: harden the current checker (0.6)

One `Place` type replaces the root, path and span-origin tables, with three answers: known, none, **unknown**. Unknown means refuse. One table states every builtin's effect. Fix Q1439 here (decided for 0.6), from the notes in `work/todo.md`, with a "reaches a compute thread" fact through calls; and Q1440 and Q1441 as queued.

**Accept when:** no caller can read "unknown" as "safe" (the type forces a choice); the matrix has no accepted unsafe program, Q1439's shapes included; every new rejection in our own code is listed with its rewrite.
Risk: medium, mostly false rejections. **Breakage: yes.** Racy task code and some unclear aliasing stop compiling. Needs migration notes.

### Stage 3: the IR in shadow mode (0.6 or next)

Lower every function to the IR, validate it, run the new move and borrow check, and *report differences only* in CI. Users see nothing.

**Accept when:** all of `src/`, `lib/` and `tests/cases` lower with no internal error; every difference from the old checker is classed as an old hole, an old false rejection or a new bug, with no new bugs left; compile time and memory are within the budget the owner sets.
Risk: low for users. The cost is running two checkers. **Breakage:** none.
**Go/no-go for the owner:** continue only if the IR finds holes stage 2 missed, or removes false rejections people meet.

### Stage 4: the IR checks moves and borrows (after 0.6)

Switch moves first, then borrows; keep the old checker as a CI comparison for one release, then delete it (`ownership.byn` and `region*.byn`, about 8,900 lines).

**Accept when:** the matrix is clean, the false-rejection count is no higher, diagnostics are at least as clear (goldens reviewed), and Lawh, Midad and Dalil build with listed edits only.
Risk: **high**; every program passes through it. **Breakage: some new errors.** Some programs refused today compile, such as separate fields (Q78).

### Stage 5: drops from the IR

Place releases from the IR's facts, one value kind at a time: locals, temporaries, then task arguments. Then delete `lowerkeep.byn`, the `ldScan*` walks and the old placement code.

**Accept when:** the matrix and all `run/` cases are clean under ASan, LSan and Fil-C; the compiler rebuilds itself with identical output; the leak ratchet does not rise; each step can be switched back alone.
Risk: **high**; a wrong release is a use after free in a *correct* program. **Breakage:** none in source; when a resource such as a file closes may change, so drop order needs spec text first.

### Stage 6: leaks that need a type (spec 033)

`Text` owns and `string` borrows; error payloads get normal releases (Q1380, Q1400, Q1438, rest of Q1413). It may ship before stage 5, but not before stage 2, since freeing more exposes hidden borrow holes.

**Accept when:** the leak ratchet has no rows and the matrix is still clean with text freed.
Risk: medium. **Breakage: yes**, source changes per spec 033, with `bayan fix` where possible.

## What we can and cannot promise

- **After stage 5, by design:** outside `unsafe` and FFI, an accepted program has no use after free, double free or use of a moved value, *if* the rules, the compiler, the runtime and the C compiler are right. Shapes the compiler cannot follow are refused.
- **After stage 2, narrower:** no data race on plain data between tasks. Atomics used in the wrong order, and Q1402's `wake()`, stay outside.
- **Tested, not proven:** the matrix covers its table, and sanitizers see only paths that run. A clean run means "no known hole", not "no hole". A small written model of the borrow rules, checked by machine, would raise confidence in the rules, not in the code.
- **Never promised:** no leaks at all (cycles, growing lists and caches are legal), no stack overflow, no logic races, or anything inside `unsafe`, `trustUnchecked` or C code.
- **Until stage 4,** the guarantees page should say "known holes are listed; more may exist".

## Owner decides

1. **Does the use after free hold 0.5.9?** Plan 061 says one the fuzzer finds does. Recommended: yes for items 0.1 and 0.2; items 0.3 and 0.4 may come later. The hole is also in 0.5.8, so shipping with it documented is possible but not advised.
2. **Direction:** D (recommended), B only, or the study's C.
3. **Refuse when unsure:** accept that some safe programs are refused until stage 4? Recommended: yes, each with a workaround in its help text.
4. **Gate strength:** does an accepted unsafe program always block a release, with exceptions only by you, by name? Recommended: yes.
5. **Q1439's rule:** refuse sharing only when a task may run on another thread (recommended; keeps splitting a list between plain tasks), or for every task?
6. **Budget** for compile time and compiler memory from stage 3. Recommended: set it from stage 3's first measurement, before the go/no-go.
7. **Order after stage 3:** `Text` (spec 033) before or after stage 4? Recommended: whichever unblocks Lawh and Midad first; both are safe after stage 2.
8. **A formal model of the rules:** now, at stage 4, or never? Recommended: at stage 4, small, and not a release gate.

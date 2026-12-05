# Narrowing scope: Neon's answer (picks option 1)
Status: received (gemini-web Neon, 2026-12-04); items await the owner's approval
Release: unscheduled
Sources: `docs/audits/2026-12-04-neon-narrowing-scope-prompt.md`

## Pick: Option 1 (with the diagnostic note, without mandatory inline LSP hints)

Keep post-guard narrowing on field paths, and keep the compiler's "ended here" diagnostic note as part of the error message without tying language readability to LSP inline annotations.

Two properties of Bayān make Option 1 substantially stronger here than in mainstream languages:

1. **Zero aliasing fixes the exact flaw that breaks field narrowing elsewhere.** Kotlin forbids smart casts on mutable `var` properties altogether because an aliased reference or another thread could null the field between the check and the use. TypeScript allows field narrowing, but unsoundly—any unrelated function call can mutate an aliased object behind the type checker's back. Because Bayān has value-type structs with no aliasing, the compiler knows with 100% soundness whether `guest.plusOne` could have changed.


2. **Option 2 turns a caught compile error into a silent stale-copy bug.** Because structs are value types, `let friend = guest.plusOne ?? return` snapshots a copy of `guest.plusOne` at the top of the function. If a maintainer later adds `plan.shuffle(ref guest)` in the middle—and `shuffle` updates or clears `guest.plusOne`—Option 1 catches the mistake at compile time and points straight to `plan.shuffle(ref guest)`. Option 2 compiles silently and seats a stale copy.


3. **Option 2 does not simplify the compiler or eliminate long-distance invalidation.** You still have to implement the entire prefix-invalidation engine for multi-line `if` blocks, and a 30-line `if guest.plusOne is not null { ... }` block has the exact same distance between check, invalidation, and use. All Option 2 saves is one level of indentation—at the cost of breaking guard-style mutation and introducing a syntactic cliff where `if p is null { return }; use(p)` fails while the control-flow-identical `if p is null { return } else { use(p) }` succeeds.



### Where each option goes wrong

**Option 1 fails on coarse-grained `ref` invalidation in long functions.** Any helper taking `ref guest` kills every active field narrowing on `guest`, even if the helper never touches `plusOne`:

```bayan
void seatParty(ref Guest guest, ref Plan plan) {
    if guest.plusOne is null { return }
    // ... 20 lines ...
    guest.markCheckedIn()        // takes `ref self` just to flip guest.checkedIn = true
    // ... 10 lines ...
    seat(guest.plusOne)          // ERROR: expected Guest, got Guest?
                                 // note: narrowing from line 2 ended at line 23 (`ref guest`)
}

```

This is real friction (not unsoundness). The fix is either reordering `markCheckedIn()`, re-checking, or explicitly snapshotting `let friend = guest.plusOne` when you genuinely want the pre-call value.

**Option 2 fails on stale snapshots and in-place mutation of optional fields.** Because `let friend` copies a value-type struct instead of aliasing the field, you cannot mutate `guest.plusOne` after a guard—and edits in between silently desync:

```bayan
void seatParty(ref Guest guest, ref Plan plan) {
    let friend = guest.plusOne ?? return   // copies Guest!
    plan.shuffle(ref guest)                // clears or swaps guest.plusOne — NO ERROR!
    assignTable(ref friend, plan)          // mutates detached copy; guest.plusOne unchanged!
    seat(friend)                           // silently seats stale copy
}

```

To actually mutate `guest.plusOne` in place under Option 2, you are forced out of guard style into nested `if` blocks (or error-prone copy-mutate-writeback). Even worse, Option 2 rejects completely safe guards on *immutable* parameters:

```bayan
void printCouple(Guest guest) {            // immutable value — can never be mutated
    if guest.plusOne is null { return }
    print(guest.plusOne.name)              // ERROR under Option 2, for no semantic reason
}

```

**Option 3 fails by leaning on an IDE to justify language readability, while adding visual clutter.** Code is routinely read in GitHub PR diffs, `git blame`, terminal logs, and documentation where no LSP is running. And inside an editor, rendering inline narrowed types on every field use pollutes dense expressions:

```bayan
// What inline LSP annotations do to chained accesses:
sendInvite(order.customer: Customer.billing: Address.email: String)

```

Hovering over `guest.plusOne` in the IDE should show `Guest (narrowed from Guest? at line 2)`, and the compiler's "ended here" note should be mandatory—that gives you the diagnostic payoff of Option 3 without making inline type noise part of the language contract.

---

## Locals vs. fields: keep one unified rule

Locals, parameters, and field paths should obey the **exact same** rule. Option 2's split—where locals stay narrowed after an early exit while field paths drop their narrowing at the `if` brace—is actively confusing in Bayān for three reasons:

* **No memory-model boundary backs the split.** In heap-reference languages, locals live on the unaliased stack while fields live on aliased heap objects, so different narrowing rules mirror a real semantic difference. In Bayān, a local struct's fields live in the exact same unaliased stack frame as standalone locals.
* **It creates a refactoring cliff.** Grouping two immutable locals `let host: Guest?; let plusOne: Guest?` into a small struct `let party = Party { host, plusOne }` would suddenly break every `if party.plusOne is null { return }` guard in the function.
* **Unifying the other way (restricting locals to `if` blocks too) hurts guard style.** Requiring `let g = guest ?? return` on every nullable parameter breaks down as soon as the early exit needs side effects (`if guest is null { log("missing"); return }`), forcing either block-bodied `??` expressions or shadowed re-bindings.

One rule—narrowing flows forward along all non-exiting paths until lexically invalidated—is simpler to teach, simpler to specify in §7.2, and consistent across every value in the language.

---

## Does `if let` still earn its place under "no synonyms"?

Yes, because **narrowing operates on places while `if let` operates on values/expressions**.

Even under Option 1, you cannot narrow a function call result (`guests.find(name)`) without binding it to a name first. Without `if let`, writing a lookup leaks a nullable variable into the enclosing scope—and makes flat `else if` chains impossible:

```bayan
// Clean with `if let`:
if let guest = vipList.find(name) {
    seatVip(guest)
} else if let guest = waitlist.find(name) {
    seatWaitlist(guest)
} else {
    turnAway(name)
}

// Without `if let`, you must nest every fallback to avoid leaking `guest: Guest?`:
{
    let guest = vipList.find(name)
    if guest is not null {
        seatVip(guest)
    } else {
        let fallback = waitlist.find(name)
        if fallback is not null {
            seatWaitlist(fallback)
        } else {
            turnAway(name)
        }
    }
}

```

Where the two forms appear to overlap—`if guest.plusOne is not null { ... }` vs. `if let friend = guest.plusOne { ... }`—they are **not** semantic synonyms under value semantics:

* `if path is not null` narrows the **place in situ**: zero copy, allows in-place mutation of `path`, and ends if a prefix is mutated.
* `if let x = expr` binds a **scoped value**: works on arbitrary rvalues/calls, enables `else if` chains, and intentionally snapshots a field when you want `friend` to survive subsequent mutations to `guest` (or want a short name for a deep path).

Do not artificially forbid field paths in `if let` (a field path is an expression, and special-casing the grammar creates weird surprises). Instead, document the idiomatic split in the spec: use `is not null` to check and operate on a place; use `if let` to bind a call result or capture a scoped snapshot.

---

## Narrowing-scope edges none of the three options cover

1. **Exact `ref` and mutation boundaries (strict prefix vs. the path itself vs. children/siblings).**
The current invalidation rule mentions "a `ref`/`move` of a prefix, a method that takes a prefix by `ref`". Be precise about four distinct cases when `guest.plusOne` is narrowed from `Guest?` to `Guest`:


* **Strict prefix (`ref guest`):** *Must end narrowing*, because the callee can assign `guest.plusOne = null`.
* **Sibling field (`guest.name = "Ali"` or `edit(ref guest.name)`):** Should *not* end narrowing—direct field access cannot touch `plusOne`.
* **Child field (`guest.plusOne.table = 4`):** Should *not* end narrowing—mutating a field inside the non-null payload cannot make `plusOne` null.
* **The path itself passed by `ref`:** Passing `ref guest.plusOne` to a parameter of type `ref Guest` (the narrowed payload inside the tagged optional) *cannot* set it to `null`, so it should **not** end narrowing! Passing `ref guest.plusOne` to a parameter expecting `ref Guest?` *can* set it to `null`, so that **must** end narrowing. Getting this right makes in-place mutation of narrowed optional fields ergonomic.


2. **Definite-assignment narrowing and join points.**
None of the options address the "ensure or initialize" pattern:
```bayan
if guest.plusOne is null {
    guest.plusOne = defaultGuest()
}
seat(guest.plusOne)   // definitely Guest on both incoming edges

```


If an assignment `path = nonNullExpr` establishes a narrowing on `path`, and narrowing sets intersect at `if`/`else` merge points, this pattern works naturally alongside early-exit guards.
3. **Intra-expression short-circuiting and non-`return` exits.**
* `&&` and `||`: `if guest.plusOne is not null && guest.plusOne.age >= 18` should narrow on the RHS of `&&`. Similarly, `if guest.plusOne is null || guest.plusOne.age < 18 { return }` should narrow both on the RHS of `||` and after the `if` via De Morgan's law.
* All diverging control flow should count as an early exit—not just `return`, but `break`, `continue` (within the current loop body before the back-edge resets it), and calls returning `never` (such as `panic`/`unreachable`).


4. **An unconsidered Option 4: split on root mutability instead of local vs. field.**
The owner's concern—someone inserting `plan.shuffle(ref guest)` and breaking code 30 lines down—can only happen when the root binding is mutable (`ref` or mutable local). On an immutable `let` local or value parameter, a narrowed field path can *never* be invalidated. Restricting post-guard field narrowing to immutable roots would eliminate spooky invalidation while keeping immutable code clean—though Option 1 is still better overall because guard-then-mutate on `ref` parameters is too useful to force into nested `if`s.


5. **What counts as a narrowable path.**
Explicitly restrict field paths to **stored struct fields** (`root.a.b`):
* **Exclude indexing (`guests[i].plusOne`):** Mutating `i` silently changes which element is addressed, turning invalidation into tracking both base and index expressions.
* **Exclude computed properties/getters (if Bayān has them):** A getter can return different values across two calls.
* **Exclude aliased boolean variables (`let ok = guest.plusOne is not null; if ok { ... }`):** Tracking indirect boolean predicates across control flow explodes spec and compiler complexity for minimal ergonomic gain.
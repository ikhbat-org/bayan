# Narrowing scope: question put to Neon
Status: received (gemini-web Neon, 2026-12-04); items await the owner's approval
Release: unscheduled
Sources: plan 028 (`docs/plans/2026-12-04-028-if-let-field-narrowing.md`)

Design question for Bayān: how far should a null check on a field reach?

Background: Bayān has value-type structs only (no classes, no references between objects, so no aliasing). Today `x is not null` narrows `let` locals and parameters from `T?` to `T` (spec §7.2). The owner decided to extend narrowing to field paths, because this should read well and work:

    if guest.plusOne is not null {
        seat(guest.plusOne)          // Guest, not Guest?
    }

We are also adding `if let friend = guest.plusOne { … }`, with `friend` scoped to the first block, for call results such as `if let guest = guests.find(name) { … }`. The `is { } x` pattern form is being retired.

A narrowing ends at an assignment to the path or a prefix of it, a `ref`/`move` of a prefix, a method that takes a prefix by `ref`, a lambda or spawn capture, or a loop back edge. When it ends, the error carries a note naming the line that ended it.

The open question: an early exit on a field path narrows it for the rest of the function:

    void seatParty(ref Guest guest, ref Plan plan) {
        if guest.plusOne is null { return }
        ... 30 lines ...
        seat(guest.plusOne)          // still Guest here
    }

The owner's concern: the narrowing lingers outside the `if`. At the use, nothing shows that `guest.plusOne` is known non-null. If someone later adds `plan.shuffle(ref guest)` in between, the error lands 30 lines away from the edit.

Options:
1. Keep it, as Kotlin and TypeScript do. Guard-style code stays short.
2. Field paths narrow only inside the `if` block. An early exit on a field must bind a name: `let friend = guest.plusOne ?? return`. Locals and parameters keep today's rule (narrowed after an early exit).
3. Keep it, but the language server shows narrowed paths inline (`guest.plusOne: Guest`), and the "ended here" note is required.

Claude's pick: 2, so a field is narrowed only where you can see the check, and the `?? return` binding form already exists for the guard case.

Please answer:
- Your pick and why, with a code example of where each option goes wrong.
- Whether locals should follow the same rule as fields, or whether the split in option 2 is itself confusing.
- Whether `if let` still earns its place under your pick (spec rule: no synonyms, one way to say each thing).
- Anything about narrowing scope that none of the three options covers.

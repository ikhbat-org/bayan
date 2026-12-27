---
id: L074
title: No accepted program writes through a read-only binding or uses a dangling reference
status: proposed
release: unscheduled
sources: laws register review 2026-12-07; BYN3100 BYN3103 BYN3303, BYN3305, BYN3306, BYN3323 BYN3324, Q745
kind: guard
scope: src/semantics/region.byn, src/semantics/region2.byn, src/semantics/ownership.byn, src/semantics/calls4.byn
---

## Statement
Outside `unsafe`, no program the checker accepts writes through a `let` or read-only binding, or reads or writes through a `ref`, `Span` or slice after its owner has moved, grown, rehashed, switched variant or left scope. Each such program is rejected: a write to a read-only binding or field with BYN3100 or BYN3103, a borrow stored in a struct field with BYN3303, a borrow that outlives its source with BYN3305, a borrow of a local returned with BYN3306, an owner modified while borrowed with BYN3323, an owner moved while borrowed with BYN3324.

## Counterexample looks like
A span read after its list grew, accepted:

```bayan
void main() {
    var List<i64> xs = [1, 2, 3]
    let s = xs.span
    xs.append(4)
    print($"{s[0]}")
}
```

or a view of a `StrBuf` read after the buffer was cleared or inserted into (an append while borrowed is allowed, Q745); or `Map.slot` reference still used after an insert rehashed the map; or `let n = 1` followed by `n = 2` accepted instead of BYN3100.

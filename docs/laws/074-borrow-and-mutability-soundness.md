---
id: L074
title: No accepted program writes through a read-only binding or uses a dangling reference
status: proposed
kind: guard
scope: src/semantics/region2.byn, src/semantics/ownership.byn, src/semantics/codes.byn (BYN3004)
---

## Statement
Outside `unsafe`, no program the checker accepts writes through a `let` or read-only binding, or reads or writes through a `ref`, `Span` or slice after its owner has moved, grown, rehashed, switched variant or left scope. Each such program is rejected, for the borrow case with BYN3004 (modified while borrowed).

## Counterexample looks like
`var xs = [1, 2, 3]; let first = ref xs[0]; xs.append(4); print(first)` accepted, so `first` reads freed storage after the list grew; or `let n = 1; n = 2` accepted; or a `Span` over a `Map` value still read after an insert rehashed the map.

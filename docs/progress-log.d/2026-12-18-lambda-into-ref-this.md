## 2026-12-18 — capturing lambdas into `ref this` methods (Lawh ask)

- Region analysis: at a call, a plain function-typed argument's environment region is not stored into `this` or a `ref`/`out` argument unless that argument is itself function-typed (`t41Stores` pairs in `src/semantics/region2.byn`); capture borrows still flow. Q367 (e) and spec §3.16 *Lifetime* record it.
- Cases: `run/lambda-into-ref-this-builder` (nested builders, loop, function-typed local), `diag/lambda-into-ref-this-leaks` (capture through body and through result, `out` function argument, `dyn` parameter, capture borrowing the receiver).

## 2026-12-19: the four leak-shape gaps closed (Q1399, Q1400, Q1401)

The owner did not accept the four known gaps (32.8 MB in `sanitize.sh --leak-shapes`). Each went to Neon one by one, on the branch chain `worker/gap1401` → `worker/gap1399` → `worker/gap1400`, then was built and run on wp1:

- Q1401, moved receiver: a `move this` method releases `this`; a borrowed switch subject temporary is released.
- Q1399, borrowed result: a bound result's temporary is held in a hidden local released at the end of the binding's block, only when every use of the binding is a plain read (`ldScanBoundBorrows`). Copying a borrowed span to an outer `var` was already BYN3002.
- Q1399, closure: the hidden `invoke` of a `dyn F` is mutating, so `t41Stores` reported every argument as stored into the closure. A plain owning argument cannot be kept that way (BYN2780), so `callMayStore` ignores the `this` target for it.
- Q1400, string result: a program-wide fresh-text summary (`ldComputeFreshText`). A statement-scoped read of such a call's text is freed with the new runtime `byn_str_release`. Non-fresh returns and strings held in containers stay with spec 033.

Cases that test the fixes: `run/borrowed-result-escapes`, `run/leak-shape-borrowed-result-live`, `run/leak-shape-string-result-live`, `run/move-this-returns-and-stores`.

Also found: the BYN2115 fix-it on a `move this` method renders `ref thismove this`.

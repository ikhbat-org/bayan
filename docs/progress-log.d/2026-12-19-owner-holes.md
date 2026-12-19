## 2026-12-19 — spec 036 R1, R3: owner holes (0.5.8 plan task 5, partial)

- `Owned<dyn I>` by-value parameters leak nothing (the callee borrows; the caller's local or statement temporary
  releases it): case `run/leak-shape-owned-param` at 0 bytes under LSan (bayan-test01).
- Known gaps for 0.6 (plan task 8a), rows in `leak-shape-gaps.tsv`: `leak-shape-gap-result` (`Result` payloads,
  65,536,000 bytes), `leak-shape-gap-error-value` (error values outside a simple `catch`, 16,384,000),
  `leak-shape-gap-strbuf` (`StrBuf` locals, 65,472,000). Still listed by name in `lowerdrop.byn`: `Owned<T>`
  (non-`dyn`), blocks nested in `scope` bodies, unbound parts of `switch move`, `for` user-iterator spills.

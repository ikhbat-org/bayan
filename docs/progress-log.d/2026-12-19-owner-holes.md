## 2026-12-19 — spec 036 R1, R3: owner holes (0.5.8 plan task 5)

- `StrBuf` locals only grown and measured are released at block exit (`ldNoteBufDecl`, pre-pass in `ldScanOwnedText`);
  case `run/leak-shape-strbuf`. `Owned<dyn I>` by-value parameters leak nothing (the caller's owner releases them):
  case `run/leak-shape-owned-param`. Known gaps for 0.6 (task 8a), rows in `leak-shape-gaps.tsv`:
  `leak-shape-gap-result` (`Result` payloads), `leak-shape-gap-error-value` (error values outside a simple `catch`);
  still listed by name in `lowerdrop.byn`: `Owned<T>` (non-`dyn`), blocks nested in `scope` bodies, unbound parts of
  `switch move`, `for` user-iterator spills, a `StrBuf` whose text is read.

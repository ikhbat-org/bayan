- **2026-12-22 — Text stored through a plain span is kept (0.5.8 leak work, plan 058).** An adversarial review of the
  release branch (Neon) found that a loop could store a view through a span inside a tuple, optional, list or generic
  struct and still have its operand freed. Checking it showed a wider case already on `dev`: the store summaries have
  no pair for a write through a plain `Span<string>` parameter, so `put(slots, by: text(3))` freed the text at the end
  of the statement. 0.5.7 is not affected. `callMayStore` and `callMayKeep` now ask `callLendsWritable`, and the
  block-lifetime walk uses the same `typeLendsWritable`. Case `run/temp-stored-through-span`.

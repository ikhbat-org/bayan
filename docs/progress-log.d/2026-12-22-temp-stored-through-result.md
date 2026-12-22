- **2026-12-22 — Three more stores a statement can hide, and an interpolation's unmarked text (0.5.8 leak work).** The
  second adversarial review (Neon) named six suspects; compiled under ASan, three were real: the operand of
  `xs.appendAll(split(text))` and `xs.replace(…)`, a `() -> Span<string>` argument, and a storing function held by an
  object behind `dyn ref readonly`. Mutexes and `Arc` copy the text they take and need nothing. Case
  `run/temp-stored-through-result`. The full test blocks then showed a stack overflow in the semantics tests at 8 MB:
  the "viewed" mark in `byn_strbuf_str` kept clang from inlining small functions that build text, and each call that was
  no longer inlined copied `Ctx` (12 KB) for its plain parameter. An interpolation's own buffer is never marked, so its
  text is now read by `byn_strbuf_text` (`.strBufTempText`), which gives most sites their old frames back.
  That covered half of it: the five `tNText` helpers (`=> $"{getText(…)}"`) copied text that was already fresh, and
  holding and releasing the inner text put them over the inlining limit too. They now return `getText`'s text itself.

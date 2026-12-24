- **2026-12-22 — checked `StrBuf` capacity arithmetic (0.5.9 follow-up).** `byn_w_bytes` computed `len + n`, `cap * 2` and
  `grown + 1` unchecked. Both growth paths now use `byn_strbuf_grown`: doubling saturates at the limit and an append past
  it panics with `out of memory`. The limit is the smaller of `INT64_MAX` and `SIZE_MAX`, less one where the block holds
  the viewed mark; `byn_strbuf_sized` uses the same limit. Test: `runtime/tests/strbuf-limits.c`.

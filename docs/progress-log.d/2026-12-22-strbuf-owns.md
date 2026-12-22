- **2026-12-22 — `StrBuf` blocks freed everywhere (0.5.8 leak work, Q1380).** A `StrBuf` is owned storage as a `List` is (`ltree.ownsHeap`), and
  the "text was viewed" mark moved from the writer to the block (`buf[cap]`, `byn_strbuf_str`): a by-value parameter or a
  loop item is a copy of the writer, so a mark on the writer would miss a view taken through it and the owner would free
  viewed text. `ldNoteBufDecl` and `byn_strbuf_own` are gone (the runtime keeps two compatibility names for the seed).

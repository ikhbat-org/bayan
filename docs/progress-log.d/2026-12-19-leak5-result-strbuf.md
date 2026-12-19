## 2026-12-19 — leak plan task 5: Result and StrBuf releases (lead-api-dpuy)

- `Result` values and error payloads are released (`lowerdrop.byn`, `bynh_rel_res_*`): `leak-shape-result` 65.5 MB → 0, `leak-shape-error-value` 16.4 MB → 0.
- `StrBuf()` locals the pre-pass finds only used in place (`ldNoteBufDecl`, `ldBufAllowed`) own their block (`byn_strbuf_own`, `BYN_WRITE_OWN`) and release it when their block ends; `finish()`/`view` of a local go through `byn_strbuf_view`, which gives the block up. Runtime version 33. `leak-shape-strbuf` 65.5 MB → 0; `run/strbuf-own-views` covers the shapes it must not free.

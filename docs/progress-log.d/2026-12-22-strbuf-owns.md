# 2026-12-22: StrBuf block ownership (`G1`, Q1380)

- Marked fresh blocks allocated during `BYN_WRITE_GROW`/`BYN_WRITE_OVER` growth as `BYN_WRITE_OWN` while keeping previously viewed blocks untouched for existing views and updating `byn_own_*` tracking in `BYN_DEBUG`.
- Emitted `byn_strbuf_view` for lvalue `StrBuf` receivers (and spilled rvalue receivers to a local `byn_writer` first) in `cprint/builtin.byn`.
- Added `.strBuf` to `ltree.dropsHandle` (and `t86DropCall` -> `byn_strbuf_release`), updated `t7StorageParts` for `BYN_WRITE_OWN`, and added `tests/cases/run/leak-shape-strbuf-places.byn` + `.stdout`.

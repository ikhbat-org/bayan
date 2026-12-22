section: Fixed
- Own fresh `StrBuf` growth blocks (`BYN_WRITE_OWN`), emit `byn_strbuf_view` for lvalue and spilled receivers, and include `StrBuf` in drop/release cleanup (`G1`, Q1380).

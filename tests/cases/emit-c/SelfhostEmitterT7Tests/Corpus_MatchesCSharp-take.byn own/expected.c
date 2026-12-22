true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
true bynh_chk_claim_main__Ledger bynh_chk_set_main__Ledger bynh_chk_move_main__Ledger bynh_chk_ret_main__Ledger
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_map_str_i64 bynh_chk_set_map_str_i64 bynh_chk_move_map_str_i64 bynh_chk_ret_map_str_i64
true bynh_chk_claim_map_str_i64 bynh_chk_set_map_str_i64 bynh_chk_move_map_str_i64 bynh_chk_ret_map_str_i64
true bynh_chk_claim_strbuf bynh_chk_set_strbuf bynh_chk_move_strbuf bynh_chk_ret_strbuf
true bynh_chk_claim_strbuf bynh_chk_set_strbuf bynh_chk_move_strbuf bynh_chk_ret_strbuf
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
false bynh_chk_claim_opt_list_i64 bynh_chk_set_opt_list_i64 bynh_chk_move_opt_list_i64 bynh_chk_ret_opt_list_i64
true bynh_chk_claim_list_list_i64 bynh_chk_set_list_list_i64 bynh_chk_move_list_list_i64 bynh_chk_ret_list_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_list_list_list_i64 bynh_chk_set_list_list_list_i64 bynh_chk_move_list_list_list_i64 bynh_chk_ret_list_list_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_map_str_list_i64 bynh_chk_set_map_str_list_i64 bynh_chk_move_map_str_list_i64 bynh_chk_ret_map_str_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
true bynh_chk_claim_list_i64 bynh_chk_set_list_i64 bynh_chk_move_list_i64 bynh_chk_ret_list_i64
helper bynh_chk_claim_list_i64
static void bynh_chk_claim_list_i64(bynt_list_i64* p, const char* file, int line) {
    byn_own_claim((*p).ptr, &(*p), "List<i64>", file, line);
}
helper bynh_chk_set_list_i64
static bynt_list_i64 bynh_chk_set_list_i64(bynt_list_i64* p, bynt_list_i64 v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop((*p).ptr, &(*p));
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_list_i64(p, file, line);
    return v;
}
helper bynh_chk_move_list_i64
static bynt_list_i64* bynh_chk_move_list_i64(bynt_list_i64* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "List<i64>", file, line);
    byn_own_release((*p).ptr);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_list_i64
static bynt_list_i64 bynh_chk_ret_list_i64(bynt_list_i64 v) {
    byn_own_release(v.ptr);
    return v;
}
helper bynh_chk_claim_i64
static void bynh_chk_claim_i64(int64_t* p, const char* file, int line) {
}
helper bynh_chk_set_i64
static int64_t bynh_chk_set_i64(int64_t* p, int64_t v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_i64(p, file, line);
    return v;
}
helper bynh_chk_move_i64
static int64_t* bynh_chk_move_i64(int64_t* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "i64", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_i64
static int64_t bynh_chk_ret_i64(int64_t v) {
    return v;
}
helper bynh_chk_claim_void
static void bynh_chk_claim_void(void* p, const char* file, int line) {
}
helper bynh_chk_set_void
static void bynh_chk_set_void(void* p, void v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_void(p, file, line);
    return v;
}
helper bynh_chk_move_void
static void* bynh_chk_move_void(void* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "void", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_void
static void bynh_chk_ret_void(void v) {
    return v;
}
helper bynh_chk_claim_main__Ledger
static void bynh_chk_claim_main__Ledger(bynt_main__Ledger* p, const char* file, int line) {
    byn_own_claim((*p).items.ptr, &(*p).items, "List<i64>", file, line);
}
helper bynh_chk_set_main__Ledger
static bynt_main__Ledger bynh_chk_set_main__Ledger(bynt_main__Ledger* p, bynt_main__Ledger v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop((*p).items.ptr, &(*p).items);
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_main__Ledger(p, file, line);
    return v;
}
helper bynh_chk_move_main__Ledger
static bynt_main__Ledger* bynh_chk_move_main__Ledger(bynt_main__Ledger* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "Ledger", file, line);
    byn_own_release((*p).items.ptr);
    if ((*p).pending.has) {
        byn_own_release((*p).pending.value.ptr);
    }
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_main__Ledger
static bynt_main__Ledger bynh_chk_ret_main__Ledger(bynt_main__Ledger v) {
    byn_own_release(v.items.ptr);
    if (v.pending.has) {
        byn_own_release(v.pending.value.ptr);
    }
    return v;
}
helper bynh_chk_claim_map_str_i64
static void bynh_chk_claim_map_str_i64(bynt_map_str_i64* p, const char* file, int line) {
    byn_own_claim((*p).keys, &(*p), "Map<string, i64>", file, line);
}
helper bynh_chk_set_map_str_i64
static bynt_map_str_i64 bynh_chk_set_map_str_i64(bynt_map_str_i64* p, bynt_map_str_i64 v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop((*p).keys, &(*p));
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_map_str_i64(p, file, line);
    return v;
}
helper bynh_chk_move_map_str_i64
static bynt_map_str_i64* bynh_chk_move_map_str_i64(bynt_map_str_i64* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "Map<string, i64>", file, line);
    byn_own_release((*p).keys);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_map_str_i64
static bynt_map_str_i64 bynh_chk_ret_map_str_i64(bynt_map_str_i64 v) {
    byn_own_release(v.keys);
    return v;
}
helper bynh_chk_claim_strbuf
static void bynh_chk_claim_strbuf(byn_writer* p, const char* file, int line) {
    byn_own_claim(byn_strbuf_block(&(*p)), &(*p), "StrBuf", file, line);
}
helper bynh_chk_set_strbuf
static byn_writer bynh_chk_set_strbuf(byn_writer* p, byn_writer v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop(byn_strbuf_block(&(*p)), &(*p));
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_strbuf(p, file, line);
    return v;
}
helper bynh_chk_move_strbuf
static byn_writer* bynh_chk_move_strbuf(byn_writer* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "StrBuf", file, line);
    byn_own_release(byn_strbuf_block(&(*p)));
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_strbuf
static byn_writer bynh_chk_ret_strbuf(byn_writer v) {
    byn_own_release(byn_strbuf_block(&v));
    return v;
}
helper bynh_chk_claim_opt_list_i64
static void bynh_chk_claim_opt_list_i64(bynt_opt_list_i64* p, const char* file, int line) {
}
helper bynh_chk_set_opt_list_i64
static bynt_opt_list_i64 bynh_chk_set_opt_list_i64(bynt_opt_list_i64* p, bynt_opt_list_i64 v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_opt_list_i64(p, file, line);
    return v;
}
helper bynh_chk_move_opt_list_i64
static bynt_opt_list_i64* bynh_chk_move_opt_list_i64(bynt_opt_list_i64* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "List<i64>\077", file, line);
    if ((*p).has) {
        byn_own_release((*p).value.ptr);
    }
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_opt_list_i64
static bynt_opt_list_i64 bynh_chk_ret_opt_list_i64(bynt_opt_list_i64 v) {
    if (v.has) {
        byn_own_release(v.value.ptr);
    }
    return v;
}
helper bynh_chk_claim_list_list_i64
static void bynh_chk_claim_list_list_i64(bynt_list_list_i64* p, const char* file, int line) {
    byn_own_claim((*p).ptr, &(*p), "List<List<i64>>", file, line);
}
helper bynh_chk_set_list_list_i64
static bynt_list_list_i64 bynh_chk_set_list_list_i64(bynt_list_list_i64* p, bynt_list_list_i64 v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop((*p).ptr, &(*p));
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_list_list_i64(p, file, line);
    return v;
}
helper bynh_chk_move_list_list_i64
static bynt_list_list_i64* bynh_chk_move_list_list_i64(bynt_list_list_i64* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "List<List<i64>>", file, line);
    byn_own_release((*p).ptr);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_list_list_i64
static bynt_list_list_i64 bynh_chk_ret_list_list_i64(bynt_list_list_i64 v) {
    byn_own_release(v.ptr);
    return v;
}
helper bynh_chk_claim_list_list_list_i64
static void bynh_chk_claim_list_list_list_i64(bynt_list_list_list_i64* p, const char* file, int line) {
    byn_own_claim((*p).ptr, &(*p), "List<List<List<i64>>>", file, line);
}
helper bynh_chk_set_list_list_list_i64
static bynt_list_list_list_i64 bynh_chk_set_list_list_list_i64(bynt_list_list_list_i64* p, bynt_list_list_list_i64 v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop((*p).ptr, &(*p));
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_list_list_list_i64(p, file, line);
    return v;
}
helper bynh_chk_move_list_list_list_i64
static bynt_list_list_list_i64* bynh_chk_move_list_list_list_i64(bynt_list_list_list_i64* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "List<List<List<i64>>>", file, line);
    byn_own_release((*p).ptr);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_list_list_list_i64
static bynt_list_list_list_i64 bynh_chk_ret_list_list_list_i64(bynt_list_list_list_i64 v) {
    byn_own_release(v.ptr);
    return v;
}
helper bynh_chk_claim_map_str_list_i64
static void bynh_chk_claim_map_str_list_i64(bynt_map_str_list_i64* p, const char* file, int line) {
    byn_own_claim((*p).keys, &(*p), "Map<string, List<i64>>", file, line);
}
helper bynh_chk_set_map_str_list_i64
static bynt_map_str_list_i64 bynh_chk_set_map_str_list_i64(bynt_map_str_list_i64* p, bynt_map_str_list_i64 v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop((*p).keys, &(*p));
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_map_str_list_i64(p, file, line);
    return v;
}
helper bynh_chk_move_map_str_list_i64
static bynt_map_str_list_i64* bynh_chk_move_map_str_list_i64(bynt_map_str_list_i64* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "Map<string, List<i64>>", file, line);
    byn_own_release((*p).keys);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_map_str_list_i64
static bynt_map_str_list_i64 bynh_chk_ret_map_str_list_i64(bynt_map_str_list_i64 v) {
    byn_own_release(v.keys);
    return v;
}
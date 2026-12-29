true bynh_chk_claim_own_odyn_main__IFn__0 bynh_chk_set_own_odyn_main__IFn__0 bynh_chk_move_own_odyn_main__IFn__0 bynh_chk_ret_own_odyn_main__IFn__0
true bynh_chk_claim_own_odyn_main__IFn__0 bynh_chk_set_own_odyn_main__IFn__0 bynh_chk_move_own_odyn_main__IFn__0 bynh_chk_ret_own_odyn_main__IFn__0
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
true bynh_chk_claim_own_odyn_main__IFn__0 bynh_chk_set_own_odyn_main__IFn__0 bynh_chk_move_own_odyn_main__IFn__0 bynh_chk_ret_own_odyn_main__IFn__0
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
helper bynh_chk_claim_own_odyn_main__IFn__0
static void bynh_chk_claim_own_odyn_main__IFn__0(byn_odyn_main__IFn__0* p, const char* file, int line) {
    byn_own_claim((*p).data, &(*p), "dyn (i64 -> i64)", file, line);
}
helper bynh_chk_set_own_odyn_main__IFn__0
static byn_odyn_main__IFn__0 bynh_chk_set_own_odyn_main__IFn__0(byn_odyn_main__IFn__0* p, byn_odyn_main__IFn__0 v, byn_own_slot* s, bool claim, const char* file, int line) {
    byn_own_drop((*p).data, &(*p));
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_own_odyn_main__IFn__0(p, file, line);
    return v;
}
helper bynh_chk_move_own_odyn_main__IFn__0
static byn_odyn_main__IFn__0* bynh_chk_move_own_odyn_main__IFn__0(byn_odyn_main__IFn__0* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "dyn (i64 -> i64)", file, line);
    byn_own_release((*p).data);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_own_odyn_main__IFn__0
static byn_odyn_main__IFn__0 bynh_chk_ret_own_odyn_main__IFn__0(byn_odyn_main__IFn__0 v) {
    byn_own_release(v.data);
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
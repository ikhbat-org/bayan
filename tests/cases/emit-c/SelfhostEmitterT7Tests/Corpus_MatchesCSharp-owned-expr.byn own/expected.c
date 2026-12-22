false bynh_chk_claim_main__Expr bynh_chk_set_main__Expr bynh_chk_move_main__Expr bynh_chk_ret_main__Expr
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_main__Expr bynh_chk_set_main__Expr bynh_chk_move_main__Expr bynh_chk_ret_main__Expr
false bynh_chk_claim_main__Expr bynh_chk_set_main__Expr bynh_chk_move_main__Expr bynh_chk_ret_main__Expr
false bynh_chk_claim_main__Expr bynh_chk_set_main__Expr bynh_chk_move_main__Expr bynh_chk_ret_main__Expr
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
false bynh_chk_claim_arena bynh_chk_set_arena bynh_chk_move_arena bynh_chk_ret_arena
helper bynh_chk_claim_main__Expr
static void bynh_chk_claim_main__Expr(byn_main_Expr* p, const char* file, int line) {
}
helper bynh_chk_set_main__Expr
static byn_main_Expr bynh_chk_set_main__Expr(byn_main_Expr* p, byn_main_Expr v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_main__Expr(p, file, line);
    return v;
}
helper bynh_chk_move_main__Expr
static byn_main_Expr* bynh_chk_move_main__Expr(byn_main_Expr* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "Expr", file, line);
    switch ((*p).tag) {
    case 1:
        byn_own_release((*p).u.add.l);
        byn_own_release((*p).u.add.r);
        break;
    case 2:
        byn_own_release((*p).u.mul.l);
        byn_own_release((*p).u.mul.r);
        break;
    default: break;
    }
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_main__Expr
static byn_main_Expr bynh_chk_ret_main__Expr(byn_main_Expr v) {
    switch (v.tag) {
    case 1:
        byn_own_release(v.u.add.l);
        byn_own_release(v.u.add.r);
        break;
    case 2:
        byn_own_release(v.u.mul.l);
        byn_own_release(v.u.mul.r);
        break;
    default: break;
    }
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
helper bynh_chk_claim_arena
static void bynh_chk_claim_arena(byn_arena** p, const char* file, int line) {
}
helper bynh_chk_set_arena
static byn_arena* bynh_chk_set_arena(byn_arena** p, byn_arena* v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_arena(p, file, line);
    return v;
}
helper bynh_chk_move_arena
static byn_arena** bynh_chk_move_arena(byn_arena** p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "Arena", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_arena
static byn_arena* bynh_chk_ret_arena(byn_arena* v) {
    return v;
}
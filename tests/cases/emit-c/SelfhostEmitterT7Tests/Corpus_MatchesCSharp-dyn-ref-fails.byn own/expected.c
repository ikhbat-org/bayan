false bynh_chk_claim_err_e bynh_chk_set_err_e bynh_chk_move_err_e bynh_chk_ret_err_e
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_dyn_main__IParser bynh_chk_set_dyn_main__IParser bynh_chk_move_dyn_main__IParser bynh_chk_ret_dyn_main__IParser
false bynh_chk_claim_str bynh_chk_set_str bynh_chk_move_str bynh_chk_ret_str
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_dyn_main__IParser bynh_chk_set_dyn_main__IParser bynh_chk_move_dyn_main__IParser bynh_chk_ret_dyn_main__IParser
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
false bynh_chk_claim_main__Digits bynh_chk_set_main__Digits bynh_chk_move_main__Digits bynh_chk_ret_main__Digits
false bynh_chk_claim_str bynh_chk_set_str bynh_chk_move_str bynh_chk_ret_str
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
false bynh_chk_claim_u8 bynh_chk_set_u8 bynh_chk_move_u8 bynh_chk_ret_u8
false bynh_chk_claim_str bynh_chk_set_str bynh_chk_move_str bynh_chk_ret_str
false bynh_chk_claim_void bynh_chk_set_void bynh_chk_move_void bynh_chk_ret_void
false bynh_chk_claim_i64 bynh_chk_set_i64 bynh_chk_move_i64 bynh_chk_ret_i64
helper bynh_chk_claim_err_e
static void bynh_chk_claim_err_e(byn_err* p, const char* file, int line) {
}
helper bynh_chk_set_err_e
static byn_err bynh_chk_set_err_e(byn_err* p, byn_err v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_err_e(p, file, line);
    return v;
}
helper bynh_chk_move_err_e
static byn_err* bynh_chk_move_err_e(byn_err* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "ParseError", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_err_e
static byn_err bynh_chk_ret_err_e(byn_err v) {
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
helper bynh_chk_claim_dyn_main__IParser
static void bynh_chk_claim_dyn_main__IParser(byn_dyn_main__IParser* p, const char* file, int line) {
}
helper bynh_chk_set_dyn_main__IParser
static byn_dyn_main__IParser bynh_chk_set_dyn_main__IParser(byn_dyn_main__IParser* p, byn_dyn_main__IParser v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_dyn_main__IParser(p, file, line);
    return v;
}
helper bynh_chk_move_dyn_main__IParser
static byn_dyn_main__IParser* bynh_chk_move_dyn_main__IParser(byn_dyn_main__IParser* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "dyn ref readonly IParser", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_dyn_main__IParser
static byn_dyn_main__IParser bynh_chk_ret_dyn_main__IParser(byn_dyn_main__IParser v) {
    return v;
}
helper bynh_chk_claim_str
static void bynh_chk_claim_str(byn_str* p, const char* file, int line) {
}
helper bynh_chk_set_str
static byn_str bynh_chk_set_str(byn_str* p, byn_str v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_str(p, file, line);
    return v;
}
helper bynh_chk_move_str
static byn_str* bynh_chk_move_str(byn_str* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "string", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_str
static byn_str bynh_chk_ret_str(byn_str v) {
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
helper bynh_chk_claim_main__Digits
static void bynh_chk_claim_main__Digits(bynt_main__Digits* p, const char* file, int line) {
}
helper bynh_chk_set_main__Digits
static bynt_main__Digits bynh_chk_set_main__Digits(bynt_main__Digits* p, bynt_main__Digits v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_main__Digits(p, file, line);
    return v;
}
helper bynh_chk_move_main__Digits
static bynt_main__Digits* bynh_chk_move_main__Digits(bynt_main__Digits* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "Digits", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_main__Digits
static bynt_main__Digits bynh_chk_ret_main__Digits(bynt_main__Digits v) {
    return v;
}
helper bynh_chk_claim_u8
static void bynh_chk_claim_u8(uint8_t* p, const char* file, int line) {
}
helper bynh_chk_set_u8
static uint8_t bynh_chk_set_u8(uint8_t* p, uint8_t v, byn_own_slot* s, bool claim, const char* file, int line) {
    *p = v;
    if (s) s->line = 0;
    if (claim) bynh_chk_claim_u8(p, file, line);
    return v;
}
helper bynh_chk_move_u8
static uint8_t* bynh_chk_move_u8(uint8_t* p, byn_own_slot* s, const char* file, int line) {
    if (s) byn_own_read(s, "u8", file, line);
    if (s) {
        s->file = file;
        s->line = line;
    }
    return p;
}
helper bynh_chk_ret_u8
static uint8_t bynh_chk_ret_u8(uint8_t v) {
    return v;
}
/* Q1380: byn_strbuf_to_text transfers an unviewed BYN_WRITE_OWN block to byn_text with zero copy and resets the writer,
 * or copies into a fresh byn_text when viewed, borrowed, or backed by a different arena. Prints one line per check,
 * then "ok". */
#define byn_release counted_release
#include "bayan-rt.h"
#undef byn_release
#include <stdio.h>
#include <string.h>

void byn_release(byn_alloc* from, void* p);

static int requests, frees, failed;

static void* counting_resize(byn_alloc* self, void* old, int64_t old_size, int64_t new_size) {
    (void)self;
    requests++;
    return byn_general.resize(&byn_general, old, old_size, new_size);
}

static byn_alloc counting = {counting_resize};

void counted_release(byn_alloc* from, void* p) {
    frees++;
    byn_release(from == &counting ? &byn_general : from, p);
}

static void report(const char* what, bool good) {
    printf("%s %s\n", what, good ? "ok" : "FAIL");
    if (!good) failed = 1;
}

int main(void) {
    /* 1. Unviewed BYN_WRITE_OWN: zero-copy transfer and reset, then reusable. */
    requests = frees = 0;
    byn_writer w = byn_strbuf_grow(&counting);
    byn_w_str(&w, BYN_STR("hello", 5));
    const uint8_t* orig = w.buf;
    int req_before = requests;
    byn_text t = byn_strbuf_to_text(&w, &counting);
    bool transferred = t.ptr == orig && t.len == 5 && t.alloc == &counting && memcmp(t.ptr, "hello", 5) == 0
        && requests == req_before && w.buf == NULL && w.len == 0 && w.cap == 0 && w.mode == BYN_WRITE_GROW;
    byn_strbuf_release(&w);
    bool no_double_free = frees == 0;
    byn_text_release(&t);
    report("unviewed transfer", transferred && no_double_free && frees == 1);

    /* Reuse after transfer allocates a fresh block and releases cleanly. */
    byn_w_str(&w, BYN_STR("again", 5));
    byn_text t2 = byn_strbuf_to_text(&w, &counting);
    bool reused = t2.len == 5 && memcmp(t2.ptr, "again", 5) == 0 && w.buf == NULL && w.len == 0;
    byn_text_release(&t2);
    report("reuse", reused && frees == 2);

    /* 2. Empty pre-sized BYN_WRITE_OWN: frees unused capacity and returns empty Text. */
    requests = frees = 0;
    byn_writer empty = byn_strbuf_sized(32, &byn_general);
    byn_text te = byn_strbuf_to_text(&empty, &byn_general);
    bool empty_ok = !te.ptr && te.len == 0 && empty.buf == NULL && empty.cap == 0 && empty.mode == BYN_WRITE_GROW;
    byn_text_release(&te);
    report("empty sized", empty_ok && frees == 0);

    /* 3. Viewed BYN_WRITE_OWN: copies into a fresh Text and preserves the view. */
    byn_arena* arena = byn_arena_new();
    byn_alloc* aa = byn_arena_alloc(arena);
    byn_writer vw = byn_strbuf_grow(aa);
    byn_w_str(&vw, BYN_STR("keep", 4));
    byn_str v = byn_strbuf_str(vw);
    byn_text tv = byn_strbuf_to_text(&vw, aa);
    bool viewed_ok = tv.ptr != v.ptr && tv.len == 4 && memcmp(tv.ptr, "keep", 4) == 0 && memcmp(v.ptr, "keep", 4) == 0
        && vw.buf == v.ptr && vw.len == 4;
    byn_text_release(&tv);
    report("viewed copy", viewed_ok && memcmp(v.ptr, "keep", 4) == 0);

    /* 4. Different arena: copies into target allocator so result does not dangle on source arena. */
    byn_writer aw = byn_strbuf_grow(aa);
    byn_w_str(&aw, BYN_STR("cross", 5));
    byn_text ta = byn_strbuf_to_text(&aw, &byn_general);
    byn_arena_free(arena);
    bool cross_ok = ta.alloc == &byn_general && ta.len == 5 && memcmp(ta.ptr, "cross", 5) == 0;
    byn_text_release(&ta);
    report("cross arena copy", cross_ok);

    /* 5. Borrowed BYN_WRITE_STRICT and unspilled BYN_WRITE_OVER: copies into owned Text. */
    uint8_t backing[16];
    byn_writer sw = {backing, 16, 0, BYN_WRITE_STRICT, NULL, 0, NULL};
    byn_w_str(&sw, BYN_STR("strict", 6));
    byn_text ts = byn_strbuf_to_text(&sw, &byn_general);
    bool strict_ok = ts.ptr != backing && ts.len == 6 && memcmp(ts.ptr, "strict", 6) == 0;
    byn_text_release(&ts);
    report("borrowed copy", strict_ok);

#ifdef BYN_DEBUG
    /* 6. Debug ownership handoff: StrBuf claim is released before Text claims the same block. */
    byn_writer dw = byn_strbuf_sized(16, &byn_general);
    byn_own_claim(byn_strbuf_block(&dw), &dw, "StrBuf", "sb.byn", 1);
    byn_w_str(&dw, BYN_STR("debug", 5));
    const uint8_t* dptr = dw.buf;
    byn_text dt = byn_strbuf_to_text(&dw, &byn_general);
    byn_own_claim(dt.ptr, &dt, "Text", "sb.byn", 2);
    bool dbg_ok = dt.ptr == dptr && dt.len == 5 && memcmp(dt.ptr, "debug", 5) == 0;
    byn_text_release(&dt);
    report("debug handoff", dbg_ok);
#endif

    if (!failed) printf("ok\n");
    return 0;
}

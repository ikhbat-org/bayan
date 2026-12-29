/* byn_strbuf_grown, the capacity arithmetic of StrBuf growth, at ordinary sizes and at its limits (numbers only: nothing
 * large is allocated), and in-place growth of a StrBuf nothing viewed. */
#include "bayan-rt.c"

#define CHECK(x) \
    do { \
        if (!(x)) { \
            printf("line %d: %s\n", __LINE__, #x); \
            return 1; \
        } \
    } while (0)

int main(void) {
    const int64_t top = BYN_STRBUF_MAX;
    CHECK(top > 0 && (uint64_t)top <= (uint64_t)SIZE_MAX);
    CHECK(byn_strbuf_grown(0, 0, 1, top) == 16);
    CHECK(byn_strbuf_grown(16, 16, 1, top) == 32);
    CHECK(byn_strbuf_grown(16, 10, 100, top) == 110);
    /* The limit of a marked block (top - 1) and of a BYN_WRITE_TEMP one (top). */
    for (int64_t limit = top - 1;; limit = top) {
        CHECK(byn_strbuf_grown(limit / 2, limit / 2, 1, limit) == limit / 2 * 2);
        CHECK(byn_strbuf_grown(limit / 2 + 1, limit / 2 + 1, 1, limit) == limit);
        CHECK(byn_strbuf_grown(limit - 1, limit - 1, 1, limit) == limit);
        CHECK(byn_strbuf_grown(0, 0, limit, limit) == limit);
        CHECK(byn_strbuf_grown(limit, limit, 1, limit) == -1);
        CHECK(byn_strbuf_grown(16, 1, limit, limit) == -1);
        if (limit == top) break;
    }
    CHECK(byn_strbuf_grown(16, 16, INT64_MAX, top) == -1);
    CHECK(byn_strbuf_grown(top, top, 1, top - 1) == -1);

    byn_writer w = byn_strbuf_grow(&byn_general);
    for (int i = 0; i < 8; i++) byn_w_str(&w, BYN_STR("0123456789abcdef", 16));
    CHECK(w.mode == BYN_WRITE_OWN && w.len == 128 && w.cap == 128 && !byn_strbuf_viewed(&w));
    for (int i = 0; i < 8; i++) CHECK(memcmp(w.buf + 16 * i, "0123456789abcdef", 16) == 0);
    byn_strbuf_release(&w);
    puts("ok");
    return 0;
}

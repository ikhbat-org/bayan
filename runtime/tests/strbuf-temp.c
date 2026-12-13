/* Grows a BYN_WRITE_TEMP writer past several blocks: the text stays intact, every growth hands the old block to the
 * allocator's resize (none abandoned), and the mode stays TEMP. Then byn_strbuf_release on a General writer, on an empty
 * one and twice in a row. */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int handed_back, calls;

static void* counting_resize(byn_alloc* self, void* old, int64_t old_size, int64_t new_size) {
    (void)self;
    (void)old_size;
    calls++;
    if (old) handed_back++;
    return realloc(old, new_size > 0 ? (size_t)new_size : 1);
}

int main(void) {
    byn_alloc a = {counting_resize};
    byn_writer w = byn_strbuf_temp(&a);
    int same = 1;
    for (int i = 0; i < 8; i++) byn_w_str(&w, BYN_STR("0123456789abcdef", 16));
    if (w.len != 128 || w.mode != BYN_WRITE_TEMP) same = 0;
    for (int j = 0; j < 8; j++)
        if (memcmp(w.buf + 16 * j, "0123456789abcdef", 16) != 0) same = 0;
    printf("cap %lld, text intact %d, resizes %d, old blocks handed back %d\n", (long long)w.cap, same, calls, handed_back);
    free(w.buf);

    byn_writer g = byn_strbuf_temp(&byn_general);
    byn_w_str(&g, BYN_STR("abc", 3));
    byn_strbuf_release(&g);
    int once = g.buf == NULL && g.cap == 0 && g.len == 0;
    byn_strbuf_release(&g);
    byn_writer e = byn_strbuf_temp(&byn_general);
    byn_strbuf_release(&e);
    printf("released %d, twice and empty ok %d\n", once, g.buf == NULL && e.buf == NULL);
    return 0;
}

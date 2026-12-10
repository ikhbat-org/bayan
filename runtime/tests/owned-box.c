/* Callbacks task 2: an `Owned<T>` box records the allocator that made it, and byn_owned_release frees with that
 * allocator whatever byn_context is then. (a) A box from a fixed-buffer allocator, released while byn_context is
 * General: the release must not hand the buffer to free() (it would crash), and the allocator sees no second request.
 * (b) A box from General, released while byn_context is the fixed allocator: freed by General. (c) The payload is
 * copied and 16-byte aligned; a zero-size box is still a box; NULL releases nothing. Prints one line, then "ok". */
#include "bayan-rt.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static _Alignas(16) unsigned char buffer[4096];
static int64_t used;
static int requests;

static void* fixed_resize(byn_alloc* self, void* old, int64_t old_size, int64_t new_size) {
    (void)self;
    (void)old;
    (void)old_size;
    requests++;
    int64_t at = (used + 15) / 16 * 16;
    if (at + new_size > (int64_t)sizeof buffer) return NULL;
    used = at + new_size;
    return buffer + at;
}

static byn_alloc fixed = {fixed_resize};

typedef struct {
    int64_t a;
    int64_t b;
    int64_t c;
} three;

int main(void) {
    int failed = 0;
    three v = {1, 2, 3};
    three* p = byn_owned_new(&v, (int64_t)sizeof v, &fixed);
    if (p->a != 1 || p->b != 2 || p->c != 3) failed = printf("payload not copied\n");
    if ((uintptr_t)p % 16 != 0) failed = printf("payload not aligned\n");
    if ((unsigned char*)p < buffer || (unsigned char*)p >= buffer + sizeof buffer) failed = printf("not from the allocator\n");
    byn_context = &byn_general;
    byn_owned_release(p);
    three* q = byn_owned_new(&v, (int64_t)sizeof v, &byn_general);
    byn_context = &fixed;
    byn_owned_release(q);
    byn_context = &byn_general;
    void* z = byn_owned_new(NULL, 0, &byn_general);
    if (!z) failed = printf("zero-size box is null\n");
    byn_owned_release(z);
    byn_owned_release(NULL);
    printf("fixed requests %d\n", requests);
    if (!failed) printf("ok\n");
    return failed;
}

/* Spec 033: a `Text` owns its block and records the allocator that made it. A counting allocator sees what a copy asks
 * for; byn_release is renamed in this file, so each free byn_text_release asks for is counted with its allocator and
 * passed on. Prints one line per check, then "ok". */
#define byn_release counted_release
#include "bayan-rt.h"
#undef byn_release
#include <stdio.h>
#include <string.h>

void byn_release(byn_alloc* from, void* p);

static int requests, frees, failed;
static byn_alloc* freed_by;

static void* counting_resize(byn_alloc* self, void* old, int64_t old_size, int64_t new_size) {
    (void)self;
    requests++;
    return byn_general.resize(&byn_general, old, old_size, new_size);
}

static byn_alloc counting = {counting_resize};

/* byn_release frees only General's blocks, and the counting allocator's blocks are General's. */
void counted_release(byn_alloc* from, void* p) {
    frees++;
    freed_by = from;
    byn_release(from == &counting ? &byn_general : from, p);
}

static void report(const char* what, bool good) {
    printf("%s %s\n", what, good ? "ok" : "FAIL");
    if (!good) failed = 1;
}

static bool cleared(byn_text t) { return !t.ptr && t.len == 0 && !t.alloc; }

#ifdef BYN_DEBUG
static int first, second;

static void claim_again(void* block) { byn_own_claim(block, &second, "Text", "own.byn", 2); }
static void read_moved(void* slot) { byn_own_read(slot, "Text", "own.byn", 4); }
#endif

int main(void) {
    byn_str s = BYN_STR("owned", 5);

    byn_text t = byn_text_copy(s, &counting);
    report("copy", requests == 1 && t.ptr != s.ptr && t.len == 5 && memcmp(t.ptr, "owned", 5) == 0 && t.alloc == &counting);
    byn_str b = byn_text_str(t);
    report("borrow", b.ptr == t.ptr && b.len == t.len);
    byn_text_release(&t);
    report("release", frees == 1 && freed_by == &counting && cleared(t));
    byn_text_release(&t);
    report("second release", frees == 1 && cleared(t));

    requests = frees = 0;
    byn_text e = byn_text_copy(BYN_STR("", 0), &counting);
    bool empty = requests == 0 && !e.ptr && e.len == 0 && e.alloc == &counting;
    byn_text_release(&e);
    report("empty", empty && frees == 0 && cleared(e));

    /* The arena's block is still there after the release: only the arena frees it. */
    byn_arena* arena = byn_arena_new();
    byn_text a = byn_text_copy(s, byn_arena_alloc(arena));
    const uint8_t* block = a.ptr;
    byn_text_release(&a);
    report("arena", freed_by == byn_arena_alloc(arena) && cleared(a) && memcmp(block, "owned", 5) == 0);
    byn_arena_free(arena);

    frees = 0;
    byn_text g = byn_text_copy(s, &byn_general);
    byn_context = &counting;
    byn_text_release(&g);
    byn_context = &byn_general;
    report("other context", frees == 1 && freed_by == &byn_general && cleared(g));

#ifdef BYN_DEBUG
    /* byn_panic_catch panics itself, ending the test, when there is no panic or its message is another one. */
    byn_text d = byn_text_copy(s, &byn_general);
    byn_own_claim(d.ptr, &first, "Text", "own.byn", 1);
    byn_panic_catch(claim_again, (void*)d.ptr, true, BYN_STR("second owner of Text: owned since own.byn:1", 43), __FILE__, __LINE__);
    report("second owner", true);
    byn_text_release(&d);
    byn_own_slot moved = {"own.byn", 3};
    byn_panic_catch(read_moved, &moved, true, BYN_STR("use of moved Text: moved at own.byn:3", 37), __FILE__, __LINE__);
    report("use of moved", true);

    /* A fixed block stands for an address malloc hands out again. The second claim panics if the release left a record. */
    static uint8_t fixed[5];
    byn_text o = {fixed, 5, NULL};
    byn_own_claim(o.ptr, &first, "Text", "own.byn", 1);
    byn_text_release(&o);
    byn_own_claim(fixed, &second, "Text", "own.byn", 2);
    byn_own_drop(fixed, &second);
    report("own record gone", true);
#endif

    if (!failed) printf("ok\n");
    return 0;
}

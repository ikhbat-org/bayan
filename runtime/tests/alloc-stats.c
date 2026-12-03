/* Plan 025 pass 2: built with -DBYN_ALLOC_STATS, a known allocation sequence and the line the runtime writes at exit to
 * $BYN_ALLOC_STATS_OUT (run.sh compares it). General: 100 bytes, grown to 300, shrunk to 20, then 50 more, both
 * released; then 1 MiB, released, and 1 MiB again, released (calls 6, bytes 470 + 2 MiB = 2097622). The peak is live
 * usable block bytes, so with releases subtracted it is about 1 MiB (one big block at a time), not 2 MiB. Arena: 10 bytes
 * (16 rounded) and 20 bytes (32 rounded), resized to 40 (48 rounded): calls 3, bytes 96. */
#include "bayan-rt.h"

int main(void) {
    void* p = byn_general.resize(&byn_general, NULL, 0, 100);
    p = byn_general.resize(&byn_general, p, 100, 300);
    p = byn_general.resize(&byn_general, p, 300, 20);
    void* q = byn_general.resize(&byn_general, NULL, 0, 50);
    byn_release(&byn_general, p);
    byn_release(&byn_general, q);
    void* big = byn_general.resize(&byn_general, NULL, 0, 1 << 20);
    byn_release(&byn_general, big);
    big = byn_general.resize(&byn_general, NULL, 0, 1 << 20);
    byn_release(&byn_general, big);
    byn_arena* a = byn_arena_new();
    byn_alloc* to = byn_arena_alloc(a);
    to->resize(to, NULL, 0, 10);
    void* r = to->resize(to, NULL, 0, 20);
    to->resize(to, r, 20, 40);
    byn_arena_free(a);
    return 0;
}

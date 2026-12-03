/* Plan 025 pass 2: built with -DBYN_ALLOC_STATS, a known allocation sequence and the line the runtime writes at exit to
 * $BYN_ALLOC_STATS_OUT (run.sh compares it). General: 100 bytes, grown to 300, shrunk to 20, then 50 more (calls 4,
 * bytes 470, live peak 300, live at the end 70). Arena: 10 bytes (16 rounded) and 20 bytes (32 rounded), resized to 40 (48 rounded): calls 3, bytes 96. */
#include "bayan-rt.h"

int main(void) {
    void* p = byn_general.resize(&byn_general, NULL, 0, 100);
    p = byn_general.resize(&byn_general, p, 100, 300);
    p = byn_general.resize(&byn_general, p, 300, 20);
    void* q = byn_general.resize(&byn_general, NULL, 0, 50);
    byn_arena* a = byn_arena_new();
    byn_alloc* to = byn_arena_alloc(a);
    to->resize(to, NULL, 0, 10);
    void* r = to->resize(to, NULL, 0, 20);
    to->resize(to, r, 20, 40);
    byn_arena_free(a);
    byn_release(&byn_general, p);
    byn_release(&byn_general, q);
    return 0;
}

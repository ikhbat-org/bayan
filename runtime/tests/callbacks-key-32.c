/* Stored callbacks, the 16 + 16 key layout (§18.1 rule 12). Built with -DBYN_CB_NARROW_KEYS, so a 64-bit host uses the
 * layout of a 32-bit target: a key is a 16-bit slot index over a 16-bit generation. Walks one slot up to the maximum
 * generation: it retires there and is never reused, and the next reserve takes another slot. With the argument `full`
 * it reserves past the registry's capacity, which panics `callback registry full` (and prints nothing first). */
#include "bayan-rt.h"
#include <stdio.h>

static int drops;

static void obj_drop(void* p) {
    (void)p;
    drops++;
}

static byn_cb_handler handler(void) {
    int* o = byn_general.resize(&byn_general, NULL, 0, (int64_t)sizeof(int));
    *o = 1;
    return (byn_cb_handler){o, obj_drop, &byn_general, false};
}

int main(int argc, char** argv) {
    if (argc > 1) {
        for (int i = 0; i <= BYN_CB_CAP; i++) byn_cb_reserve(handler(), "main.byn", __LINE__);
        return 0; /* not reached: the reserve past the capacity panics */
    }

    void* k = byn_cb_reserve(handler(), "main.byn", __LINE__);
    printf("key %llu index %llu gen %llu bits %d fits32 %d\n", (unsigned long long)(uintptr_t)k,
           (unsigned long long)byn_cb_index_of(k), (unsigned long long)byn_cb_generation_of(k), BYN_CB_KEY_BITS,
           (uintptr_t)k <= 0xFFFFFFFFu);

    /* Releasing and reserving again reuses the same slot under the next generation, up to the maximum. */
    for (int i = 1; i < (int)BYN_CB_GEN_MAX - 1; i++) {
        byn_cb_release(k);
        k = byn_cb_reserve(handler(), "main.byn", __LINE__);
    }
    printf("before-max index %llu gen %llu drops %d\n", (unsigned long long)byn_cb_index_of(k),
           (unsigned long long)byn_cb_generation_of(k), drops);

    /* The release that reaches the maximum retires the slot: its state is retired, and the handler is still dropped. */
    void* last = k;
    byn_cb_release(k);
    printf("retired %d drops %d\n", byn_cb_state_of(last) == BYN_CB_RETIRED, drops);

    /* The next reserve takes another slot, at generation 1. */
    void* n = byn_cb_reserve(handler(), "main.byn", __LINE__);
    printf("next index %llu gen %llu\n", (unsigned long long)byn_cb_index_of(n),
           (unsigned long long)byn_cb_generation_of(n));
    byn_cb_release(n); /* a live key at exit is reported as a leak (spec §18.1 rule 20) */
    printf("ok\n");
    return 0;
}

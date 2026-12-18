/* Stored callbacks, a registry past its first chunk (§18.1 rule 12). Reserves 10000 handlers (the table starts at 4096
 * slots and grows in doubling chunks that never move), calls the first and the last, releases them all, and checks the
 * first slot is reused under the next generation. */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>

#define N 10000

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

static int call(void* key) {
    void* h = NULL;
    if (!byn_cb_enter(key, false, &h, "main.byn", __LINE__)) return 0;
    byn_cb_exit(key);
    return 1;
}

int main(void) {
    void** keys = malloc(sizeof(void*) * N);
    keys[0] = byn_cb_reserve(handler(), "main.byn", __LINE__);
    printf("first idx %llu gen %llu\n", (unsigned long long)byn_cb_index_of(keys[0]),
           (unsigned long long)byn_cb_generation_of(keys[0]));
    for (int i = 1; i < N; i++) keys[i] = byn_cb_reserve(handler(), "main.byn", __LINE__);
    printf("reserved %d last idx %llu drops %d\n", N, (unsigned long long)byn_cb_index_of(keys[N - 1]), drops);
    printf("early-call %d late-call %d\n", call(keys[0]), call(keys[N - 1]));
    for (int i = 0; i < N; i++) byn_cb_release(keys[i]);
    printf("released drops %d\n", drops);
    void* k = byn_cb_reserve(handler(), "main.byn", __LINE__);
    printf("reuse idx %llu gen %llu\n", (unsigned long long)byn_cb_index_of(k), (unsigned long long)byn_cb_generation_of(k));
    byn_cb_release(k);
    free(keys);
    printf("ok\n");
    return 0;
}

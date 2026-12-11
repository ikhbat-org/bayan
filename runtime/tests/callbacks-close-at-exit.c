/* Stored callbacks, close at exit (§18.1 rule 20). Reserves a live handler, a closing one, a tombstone, a permanent one and
 * a released one, then closes the registry. Closing runs no handler and no drop: the counter does not move, and a call
 * after close returns its else value. Stdout is the trace; in a debug build stderr holds the leak report, one line per
 * live or closing slot that is not permanent (`callback leak: reserved at F:L`) and one per tombstone
 * (`callback tombstone: reserved at F:L`), in slot order. The reserve locations are literal, so the report is stable. */
#include "bayan-rt.h"
#include <stdio.h>

static int drops;

static void obj_drop(void* p) {
    (void)p;
    drops++;
}

static byn_cb_handler handler(bool permanent) {
    int* o = byn_general.resize(&byn_general, NULL, 0, (int64_t)sizeof(int));
    *o = 1;
    return (byn_cb_handler){o, obj_drop, &byn_general, permanent};
}

int main(void) {
    void* live = byn_cb_reserve(handler(false), "main.byn", 12);
    void* closing = byn_cb_reserve(handler(false), "main.byn", 14);
    byn_cb_begin_close(closing);
    void* tomb = byn_cb_reserve(handler(false), "main.byn", 16);
    byn_cb_begin_close(tomb);
    byn_cb_tombstone(tomb);
    byn_cb_reserve(handler(true), "main.byn", 18); /* permanent: never reported */
    void* gone = byn_cb_reserve(handler(false), "main.byn", 20);
    byn_cb_release(gone);

    printf("before-close drops %d\n", drops);
    byn_cb_close_at_exit();

    void* h = NULL;
    int entered = byn_cb_enter(live, false, &h, "main.byn", 22);
    printf("after-close drops %d enter %d\n", drops, entered);
    printf("ok\n");
    return 0;
}

/* Stored callbacks, close on abort (§18.1 rule 20). A panic closes the registry before its hook runs: the hook calls
 * byn_cb_enter on a live handler, and gets the else value (0), so the handler does not run. Stdout is the hook's line;
 * stderr is the debug leak report (printed by the close, before the panic line) and then the panic. Run with no argument.
 * The reserve location is literal, so the report is stable. */
#include "bayan-rt.h"
#include <stdio.h>

static void* key;

static void hook(byn_panic_info info) {
    (void)info;
    void* h = NULL;
    int entered = byn_cb_enter(key, false, &h, "main.byn", 4);
    printf("hook-enter %d\n", entered);
}

static void obj_drop(void* p) { (void)p; }

int main(void) {
    int* o = byn_general.resize(&byn_general, NULL, 0, (int64_t)sizeof(int));
    *o = 1;
    key = byn_cb_reserve((byn_cb_handler){o, obj_drop, &byn_general, false}, "main.byn", 5);
    byn_on_panic = hook;
    byn_panic("boom", "main.byn", 9);
    return 0; /* not reached */
}

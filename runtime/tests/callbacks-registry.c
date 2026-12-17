/* Stored callbacks, the registry (§18.1 rules 6, 9, 10, 13, 14), on the default key layout. Walks the state transitions of
 * rule 6: live, a call, closing (C may still call), released at depth 0 (dropped, freed, free) with a stale release after
 * it that does nothing; reuse under a new generation; draining (a release inside a call, with a reserve meanwhile taking
 * another slot); tombstone (C's one call frees it); a release of a tombstone; and a tombstone begun inside a call, which
 * drains. Prints a trace, then "ok". With an argument it runs one panic case, which prints nothing and aborts:
 * stale (a call on a released key), closed-stale and closed-foreign (the same after the registry closed), reentered (a `ref this` call inside a call), foreign (a call from another thread). */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <pthread.h>
#endif

static int drops;

typedef struct obj {
    int id;
} obj;

static void obj_drop(void* p) {
    (void)p;
    drops++;
}

static byn_cb_handler handler(int id) {
    obj* o = byn_general.resize(&byn_general, NULL, 0, (int64_t)sizeof(obj));
    o->id = id;
    return (byn_cb_handler){o, obj_drop, &byn_general, false};
}

static const char* state_name(void* key) {
    switch (byn_cb_state_of(key)) {
    case BYN_CB_FREE: return "free";
    case BYN_CB_LIVE: return "live";
    case BYN_CB_CLOSING: return "closing";
    case BYN_CB_TOMBSTONE: return "tombstone";
    case BYN_CB_DRAINING: return "draining";
    case BYN_CB_RETIRED: return "retired";
    }
    return "?";
}

/* A call the registry accepts: the handler's id, or -1 when the else value is returned. The depth is back at its start. */
static int call(void* key) {
    void* h = NULL;
    if (!byn_cb_enter(key, false, &h, "main.byn", __LINE__)) return -1;
    int id = ((obj*)h)->id;
    byn_cb_exit(key);
    return id;
}

#ifndef _WIN32
static void* foreign_thread(void* key) {
    void* h = NULL;
    byn_cb_enter(key, false, &h, "main.byn", __LINE__); /* another thread: panics */
    return NULL;
}
#endif

static int panic_case(const char* which) {
    void* k = byn_cb_reserve(handler(7), "main.byn", __LINE__);
    void* h = NULL;
    if (strcmp(which, "stale") == 0) {
        byn_cb_release(k);
        byn_cb_enter(k, false, &h, "main.byn", __LINE__);
    } else if (strcmp(which, "closed-stale") == 0) {
        byn_cb_release(k);
        byn_cb_close_at_exit(); /* misuse still panics once the registry is closed */
        byn_cb_enter(k, false, &h, "main.byn", __LINE__);
    } else if (strcmp(which, "closed-foreign") == 0) {
#ifndef _WIN32
        pthread_t t;
        byn_cb_close_at_exit();
        pthread_create(&t, NULL, foreign_thread, k);
        pthread_join(t, NULL);
#endif
    } else if (strcmp(which, "reentered") == 0) {
        byn_cb_enter(k, true, &h, "main.byn", __LINE__);
        byn_cb_enter(k, true, &h, "main.byn", __LINE__);
    } else if (strcmp(which, "foreign") == 0) {
#ifndef _WIN32
        pthread_t t;
        pthread_create(&t, NULL, foreign_thread, k);
        pthread_join(t, NULL);
#endif
    }
    return 0; /* a panic case never gets here */
}

int main(int argc, char** argv) {
    if (argc > 1) return panic_case(argv[1]);

    /* Live, called, closing, released at depth 0. */
    void* a = byn_cb_reserve(handler(1), "main.byn", __LINE__);
    printf("reserve %s idx %llu gen %llu key %llu bits %d\n", state_name(a), (unsigned long long)byn_cb_index_of(a),
           (unsigned long long)byn_cb_generation_of(a), (unsigned long long)(uintptr_t)a, BYN_CB_KEY_BITS);
    printf("call %d\n", call(a));
    int closing = byn_cb_begin_close(a);
    printf("begin-close %d %s\n", closing, state_name(a));
    printf("closing-call %d\n", call(a));
    byn_cb_release(a);
    printf("release %s drops %d gen %llu\n", state_name(a), drops, (unsigned long long)byn_cb_generation_of(a));
    byn_cb_release(a); /* stale: nothing moves */
    printf("stale-release %s drops %d gen %llu begin-close %d\n", state_name(a), drops,
           (unsigned long long)byn_cb_generation_of(a), byn_cb_begin_close(a));

    /* The freed slot is reused under the next generation. */
    void* b = byn_cb_reserve(handler(2), "main.byn", __LINE__);
    printf("reuse idx %llu gen %llu key %llu\n", (unsigned long long)byn_cb_index_of(b),
           (unsigned long long)byn_cb_generation_of(b), (unsigned long long)(uintptr_t)b);

    /* Released inside a call: draining, the handler alive until the call returns; a reserve meanwhile takes another slot. */
    void* h = NULL;
    byn_cb_enter(b, false, &h, "main.byn", __LINE__);
    byn_cb_release(b);
    printf("draining %s depth %lld drops %d\n", state_name(b), (long long)byn_cb_depth_of(b), drops);
    printf("handler during drain %d\n", ((obj*)h)->id);
    void* c = byn_cb_reserve(handler(3), "main.byn", __LINE__);
    printf("reserve-while-draining idx %llu %s key %llu\n", (unsigned long long)byn_cb_index_of(c), state_name(c),
           (unsigned long long)(uintptr_t)c);
    byn_cb_exit(b);
    printf("exit %s drops %d\n", state_name(b), drops);

    /* Tombstone: a OnceKey whose handler is dropped when its registration closes; C's one call frees the slot. */
    void* d = byn_cb_reserve(handler(4), "main.byn", __LINE__);
    int closed = byn_cb_begin_close(d);
    int tomb = byn_cb_tombstone(d);
    printf("tombstone begin %d made %d %s drops %d\n", closed, tomb, state_name(d), drops);
    int once = call(d);
    printf("once-call %d %s\n", once, state_name(d));

    /* Releasing a tombstone frees its slot, and its key goes stale. */
    void* e = byn_cb_reserve(handler(5), "main.byn", __LINE__);
    byn_cb_begin_close(e);
    byn_cb_tombstone(e);
    byn_cb_release(e);
    printf("tombstone-release %s drops %d begin-close %d\n", state_name(e), drops, byn_cb_begin_close(e));

    /* A tombstone begun inside a call drains: the call's return drops the handler. */
    void* f = byn_cb_reserve(handler(6), "main.byn", __LINE__);
    byn_cb_enter(f, false, &h, "main.byn", __LINE__);
    byn_cb_begin_close(f);
    int inside = byn_cb_tombstone(f);
    printf("tombstone-in-call %d %s depth %lld\n", inside, state_name(f), (long long)byn_cb_depth_of(f));
    byn_cb_exit(f);
    printf("tombstone-in-call-exit %s drops %d\n", state_name(f), drops);

    /* Nested draining: two read-only calls (a read-only method re-enters, rule 13), released inside the inner one. The
     * handler lives until the outermost return, so the inner exit leaves it alive and undropped. */
    void* n = byn_cb_reserve(handler(8), "main.byn", __LINE__);
    void* n1 = NULL;
    void* n2 = NULL;
    byn_cb_enter(n, false, &n1, "main.byn", __LINE__);
    byn_cb_enter(n, false, &n2, "main.byn", __LINE__);
    printf("nested depth %lld drops %d\n", (long long)byn_cb_depth_of(n), drops);
    byn_cb_release(n);
    printf("nested-released %s depth %lld drops %d\n", state_name(n), (long long)byn_cb_depth_of(n), drops);
    byn_cb_exit(n);
    printf("nested-inner-exit %s depth %lld drops %d alive %d\n", state_name(n), (long long)byn_cb_depth_of(n), drops,
           ((obj*)n1)->id);
    byn_cb_exit(n);
    printf("nested-outer-exit %s depth %lld drops %d\n", state_name(n), (long long)byn_cb_depth_of(n), drops);

    printf("ok\n");
    return 0;
}

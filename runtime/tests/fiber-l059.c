/* L059: No child outlives its scope (spec 027 R2). Seeded random scope trees on a fake clock: each scope leaves by
 * one exit form, picked per scope: normal end, `return`, `break`, `continue`, `try` unwinding out of it (an early exit,
 * as the emitter lowers each of the four), a child failure, a `timeout:` or `until:` deadline, and a cancel of the
 * scope through an attached CancelSource cell that a child cancels. Children sleep, yield, fail now and then, and open
 * nested scopes of their own with random exit forms, so the cancel of an outer scope also reaches inner ones. After
 * every byn_scope_exit the driver checks that every child that scope spawned has returned from its body and that the
 * scope's live-child count is 0 with no child left on its list. Prints one count line per exit form on stderr, then "ok", else
 * the failing seed, form and depth. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

#define MS 1000000
#define SEEDS 400
#define DEADLINE_CODE 9001u
#define FAIL_CODE 9002u

enum { NORMAL, RETURN, BREAK, CONTINUE, TRY, CHILD_FAILURE, TIMEOUT, UNTIL, CANCEL, FORMS };
static const char* const form_name[FORMS] = {"normal",  "return", "break", "continue", "try",
                                             "failure", "timeout", "until", "cancel"};

static int failed;
static long violations; /* printed: the first 5, then the total */
static uint64_t rng;
static unsigned seed;
static int64_t fake_now;
static long runs[FORMS], children[FORMS], max_depth_seen;

static int64_t fake_clock(void) { return fake_now; }
static void fake_wait(int64_t until) {
    if (until > fake_now) fake_now = until;
}

static uint32_t rnd(uint32_t n) {
    rng ^= rng << 13;
    rng ^= rng >> 7;
    rng ^= rng << 17;
    return (uint32_t)(rng % n);
}

/* One scope under test: the scope, its cancel cell, and the count of children spawned into it and ended. */
typedef struct tracker {
    byn_scope s;
    byn_cancel_cell cell;
    int form;
    int depth;
    long spawned;
    long ended;
} tracker;

typedef struct child_arg {
    tracker* t;
    int role; /* 0 plain, 1 the failing child, 2 the cell canceler */
} child_arg;

#define POOL 4096
static child_arg pool[POOL];
static int pool_used;

static uint32_t run_scope(int depth);

/* A random sleep or yield; true when it returned the cancel status. */
static bool pause_once(void) {
    if (rnd(4) == 0) return byn_sched_yield() == BYN_STATUS_CANCELED;
    return byn_sched_sleep((int64_t)rnd(30) * MS) == BYN_STATUS_CANCELED;
}

static uint32_t child_body(void* p, void** payload) {
    child_arg* a = p;
    *payload = NULL;
    uint32_t st = 0;
    if (a->role == 2) {
        if (!pause_once()) byn_cancel_cell_cancel(&a->t->cell);
    } else if (a->role == 1) {
        st = pause_once() ? BYN_STATUS_CANCELED : FAIL_CODE;
    } else {
        int steps = 1 + (int)rnd(4);
        for (int i = 0; i < steps && st == 0; i++) {
            if (a->t->depth < 3 && rnd(5) == 0) {
                st = run_scope(a->t->depth + 1);
            } else if (pause_once()) {
                st = BYN_STATUS_CANCELED;
            }
        }
        if (st == 0 && rnd(12) == 0) st = FAIL_CODE;
    }
    a->t->ended++;
    return st;
}

static void spawn_child(tracker* t, int role) {
    if (pool_used == POOL) {
        printf("pool exhausted at seed %u\n", seed);
        failed = 1;
        return;
    }
    child_arg* a = &pool[pool_used++];
    *a = (child_arg){.t = t, .role = role};
    if (byn_scope_spawn(&t->s, child_body, a) == 0) t->spawned++;
}

/* Opens a scope in the running fiber, spawns into it, leaves it by a random exit form, then checks L059. Returns the
 * exit's status, which the caller passes on as its own unwind or failure. */
static uint32_t run_scope(int depth) {
    tracker t = {.form = (int)rnd(FORMS), .depth = depth};
    if (depth > max_depth_seen) max_depth_seen = depth;
    byn_scope_open(&t.s, (int64_t)rnd(4));
    if (t.form == TIMEOUT) byn_scope_timeout(&t.s, (int64_t)rnd(40) * MS, DEADLINE_CODE);
    if (t.form == UNTIL) byn_scope_deadline(&t.s, fake_now + (int64_t)rnd(40) * MS, DEADLINE_CODE);
    if (t.form == CANCEL) {
        byn_cancel_cell_init(&t.cell);
        byn_scope_attach(&t.s, &t.cell);
    }
    bool early = t.form == RETURN || t.form == BREAK || t.form == CONTINUE || t.form == TRY;
    int n = (int)rnd(6);
    int special = (t.form == CHILD_FAILURE || t.form == CANCEL) ? (int)rnd((uint32_t)n + 1) : -1;
    for (int i = 0; i <= n; i++) {
        if (i == special) spawn_child(&t, t.form == CHILD_FAILURE ? 1 : 2);
        if (i < n) spawn_child(&t, 0);
        if (rnd(3) == 0 && pause_once()) {
            early = true; /* the body was canceled: it unwinds to the scope's exit */
            break;
        }
    }
    if (!early && rnd(2) == 0 && pause_once()) early = true;
    uint32_t st = byn_scope_exit(&t.s, early);
    runs[t.form]++;
    children[t.form] += t.spawned;
    if (t.ended != t.spawned || t.s.live != 0 || t.s.children != NULL) {
        if (++violations <= 5)
            printf("L059 violated: seed %u, form %s, depth %d: spawned %ld, ended %ld, live %lld\n", seed,
                   form_name[t.form], depth, t.spawned, t.ended, (long long)t.s.live);
        failed = 1;
    }
    return st;
}

static void top(void* p) {
    (void)p;
    for (int i = 0; i < 4; i++) run_scope(0);
}

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);
    for (seed = 1; seed <= SEEDS; seed++) {
        rng = 0x9E3779B97F4A7C15ull ^ ((uint64_t)seed * 0x100000001B3ull);
        fake_now = 0;
        pool_used = 0;
        byn_sched_spawn(top, NULL);
        byn_sched_run();
    }
    byn_sched_set_clock(NULL, NULL);
    for (int f = 0; f < FORMS; f++) {
        fprintf(stderr, "L059 %s: %ld scopes, %ld children\n", form_name[f], runs[f], children[f]);
        if (runs[f] == 0 || children[f] == 0) {
            printf("L059 %s never ran with a child\n", form_name[f]);
            failed = 1;
        }
    }
    if (max_depth_seen < 2) {
        printf("L059 nesting never reached depth 2\n");
        failed = 1;
    }
    if (violations) printf("L059 violated %ld times\n", violations);
    if (!failed) printf("ok\n");
    return failed;
}

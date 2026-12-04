/* Cancel cells (spec 027 T80), on a fake clock: (a) two scopes with separate sources: canceling one unwinds only its
 * scope, whose exit returns 0 so control continues after it, while the other runs to its end; (b) a source canceled
 * after its scope ended does nothing but reads canceled, and attaching it to a new scope cancels that scope before its
 * body's first suspend point; (c) an enclosing scope's cancel pending with the source's continues outward, in either
 * order; (d) one source attached to two live scopes (siblings, and nested) cancels both; (e) with a deadline: a source
 * canceled first ends the scope normally, else the deadline fails it; (f) a body canceling its own source; every exit
 * leaves the cell's list empty. Prints the traces, then "ok", else one line per failed check. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

static int failed;
static char trace[512];
static size_t tlen;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

static void note(const char* s) {
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s);
}

static void flush(const char* label) {
    printf("%s%s\n", label, trace);
    tlen = 0;
    trace[0] = 0;
}

static int64_t fake_now;
static int64_t fake_clock(void) { return fake_now; }
static void fake_wait(int64_t until) {
    if (until > fake_now) fake_now = until;
}

static void note_at(const char* what) {
    char at[64];
    snprintf(at, sizeof at, "%s@%lld", what, (long long)(fake_now / 1000000));
    note(at);
}

static void note_exit(const char* who, uint32_t st) {
    char at[64];
    if (st == BYN_STATUS_CANCELED) snprintf(at, sizeof at, "%s-exit:canceled", who);
    else snprintf(at, sizeof at, "%s-exit:%u", who, st);
    note_at(at);
}

#define MS 1000000
#define DEADLINE 7

typedef struct {
    const char* name;
    int64_t ms;
} job;

/* Sleeps j->ms; notes its unwind or its end. */
static uint32_t sleeper(void* arg, void** payload) {
    (void)payload;
    const job* j = arg;
    char what[48];
    uint32_t st = byn_sched_sleep(j->ms * MS);
    snprintf(what, sizeof what, "%s-%s", j->name, st ? "unwinds" : "done");
    note_at(what);
    return st;
}

/* A fiber owning `scope(cancel: c) { spawn sleeper }`, then a note after the block. */
typedef struct {
    const char* name;
    byn_cancel_cell* cell;
    int64_t ms;
    int64_t timeout_ms; /* 0: none */
} owner_args;

static void owner_main(void* p) {
    owner_args* a = p;
    job j = {a->name, a->ms};
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_attach(&s, a->cell);
    if (a->timeout_ms) byn_scope_timeout(&s, a->timeout_ms * MS, DEADLINE);
    byn_scope_spawn(&s, sleeper, &j);
    note_exit(a->name, byn_scope_exit(&s, false));
    for (byn_scope* t = a->cell->scopes; t; t = t->cell_next)
        if (t == &s) fail("a scope stayed on its cell's list after its exit");
    if (byn_sched_yield() != 0) fail("the source's cancel outlived the scope");
}

typedef struct {
    byn_cancel_cell* cell;
    int64_t ms;
} cancel_args;

static void canceler_main(void* p) {
    cancel_args* a = p;
    byn_sched_sleep(a->ms * MS);
    note_at("cancel");
    byn_cancel_cell_cancel(a->cell);
}

static void start(void) {
    fake_now = 0;
}

static void finish(const char* label) {
    byn_sched_run();
    flush(label);
}

/* ── (a) two sources ── */

static void two_sources(void) {
    byn_cancel_cell c1, c2;
    byn_cancel_cell_init(&c1);
    byn_cancel_cell_init(&c2);
    owner_args a1 = {"one", &c1, 100, 0}, a2 = {"two", &c2, 100, 0};
    cancel_args k = {&c1, 10};
    start();
    byn_sched_spawn(owner_main, &a1);
    byn_sched_spawn(owner_main, &a2);
    byn_sched_spawn(canceler_main, &k);
    finish("two-sources");
    if (c1.scopes || c2.scopes) fail("a scope stayed on its cell's list");
    printf("two-sources isCanceled %d %d\n", byn_cancel_cell_is_canceled(&c1), byn_cancel_cell_is_canceled(&c2));
}

/* ── (b) canceled after its scope ── */

static byn_cancel_cell late_cell;

static void late_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_attach(&s, &late_cell);
    byn_sched_sleep(10 * MS);
    note_exit("first", byn_scope_exit(&s, false));
    byn_cancel_cell_cancel(&late_cell);
    note_at(byn_cancel_cell_is_canceled(&late_cell) ? "late-cancel-reads-canceled" : "late-cancel-unread");
    if (byn_sched_sleep(10 * MS) != 0) fail("a cancel after the scope ended reached its owner");
    byn_scope_open(&s, 0);
    byn_scope_attach(&s, &late_cell);
    note_at(byn_sched_sleep(10 * MS) == BYN_STATUS_CANCELED ? "second-body-canceled" : "second-body-ran");
    note_exit("second", byn_scope_exit(&s, true));
}

/* ── (c) outer and inner ── */

static byn_cancel_cell inner_cell;
static byn_scope* outer_scope;
static int inner_first;

static uint32_t inner_owner(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    job j = {"grandchild", 100};
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_attach(&s, &inner_cell);
    byn_scope_spawn(&s, sleeper, &j);
    uint32_t st = byn_scope_exit(&s, false);
    note_exit("inner", st);
    return st;
}

static void both_canceler(void* p) {
    (void)p;
    byn_sched_sleep(10 * MS);
    if (inner_first) byn_cancel_cell_cancel(&inner_cell);
    byn_scope_cancel(outer_scope);
    if (!inner_first) byn_cancel_cell_cancel(&inner_cell);
}

static void outer_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    outer_scope = &s;
    byn_scope_spawn(&s, inner_owner, NULL);
    note_exit("outer", byn_scope_exit(&s, false));
}

static void outer_and_inner(int first) {
    byn_cancel_cell_init(&inner_cell);
    inner_first = first;
    start();
    byn_sched_spawn(outer_main, NULL);
    byn_sched_spawn(both_canceler, NULL);
    finish(first ? "inner-then-outer" : "outer-then-inner");
}

/* ── (d) attached twice ── */

static byn_cancel_cell twice_cell;

static uint32_t nested_inner(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    job j = {"inner-child", 100};
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_attach(&s, &twice_cell);
    byn_scope_spawn(&s, sleeper, &j);
    uint32_t st = byn_scope_exit(&s, false);
    note_exit("inner", st);
    return st;
}

static void nested_outer(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_attach(&s, &twice_cell);
    byn_scope_spawn(&s, nested_inner, NULL);
    note_exit("outer", byn_scope_exit(&s, false));
    if (twice_cell.scopes) fail("the nested scopes stayed on the cell's list");
}

static void attached_twice(void) {
    byn_cancel_cell_init(&twice_cell);
    owner_args a1 = {"left", &twice_cell, 100, 0}, a2 = {"right", &twice_cell, 100, 0};
    cancel_args k = {&twice_cell, 10};
    start();
    byn_sched_spawn(owner_main, &a1);
    byn_sched_spawn(owner_main, &a2);
    byn_sched_spawn(canceler_main, &k);
    finish("twice-siblings");
    if (twice_cell.scopes) fail("the sibling scopes stayed on the cell's list");

    byn_cancel_cell_init(&twice_cell);
    start();
    byn_sched_spawn(nested_outer, NULL);
    byn_sched_spawn(canceler_main, &k);
    finish("twice-nested");
}

/* ── (e) with a deadline ── */

static void with_deadline(void) {
    byn_cancel_cell c;
    byn_cancel_cell_init(&c);
    owner_args a = {"src", &c, 1000, 50};
    cancel_args k = {&c, 10};
    start();
    byn_sched_spawn(owner_main, &a);
    byn_sched_spawn(canceler_main, &k);
    finish("cancel-before-deadline");

    byn_cancel_cell_init(&c);
    owner_args b = {"src", &c, 1000, 50};
    start();
    byn_sched_spawn(owner_main, &b);
    finish("deadline-no-cancel");
}

/* ── (f) a body canceling its own source ── */

static void self_main(void* p) {
    (void)p;
    byn_cancel_cell c;
    byn_cancel_cell_init(&c);
    job j = {"child", 100};
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_attach(&s, &c);
    byn_scope_spawn(&s, sleeper, &j);
    byn_sched_sleep(5 * MS);
    byn_cancel_cell_cancel(&c);
    note_at(byn_sched_yield() == BYN_STATUS_CANCELED ? "body-canceled" : "body-ran");
    note_exit("self", byn_scope_exit(&s, true));
    if (c.scopes) fail("the self-canceled scope stayed on the list");
}

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);
    two_sources();
    byn_cancel_cell_init(&late_cell);
    start();
    byn_sched_spawn(late_main, NULL);
    finish("late");
    outer_and_inner(1);
    outer_and_inner(0);
    attached_twice();
    with_deadline();
    start();
    byn_sched_spawn(self_main, NULL);
    finish("self");
    if (!failed) printf("ok\n");
    return failed;
}

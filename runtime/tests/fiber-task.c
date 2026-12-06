/* Tasks (spec 027 T56, R3), on a fake clock: (a) joining two tasks in the other order than they end returns each
 * child's status and the result it stored, the second at once; (b) under the default policy a child's failure
 * cancels the joining owner, whose join returns the cancel status at the failure's time, the sibling is canceled and
 * the scope's exit returns the failure with its payload while the task's payload stays empty; (c) with collect a
 * failure stays in its task (status and payload), the sibling runs to its end and the scope's exit returns 0; (d) a
 * join with a cancel already pending returns at once and its release keeps the block of the still running child;
 * (e) byn_task_release unlinks and frees a joined task, and byn_task_free_all frees the rest and empties the list.
 * Prints the traces, then "ok", else one line per failed check. Run under ASan it also shows no block leaks. */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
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

static void note_status(const char* who, uint32_t st) {
    char at[64];
    if (st == BYN_STATUS_CANCELED) snprintf(at, sizeof at, "%s:canceled", who);
    else snprintf(at, sizeof at, "%s:%u", who, st);
    note_at(at);
}

#define MS 1000000

/* A task record as the emitter lays it out: the byn_task first, then the child's arguments and result. */
typedef struct {
    byn_task task;
    const char* name;
    int64_t ms;
    uint32_t fails; /* 0, or the code it fails with after its sleep */
    int64_t result;
} job;

static uint32_t worker(void* arg, void** payload) {
    job* j = arg;
    char what[48];
    uint32_t st = byn_sched_sleep(j->ms * MS);
    snprintf(what, sizeof what, "%s-%s", j->name, st ? "canceled" : j->fails ? "fails" : "done");
    note_at(what);
    if (st) return st;
    if (j->fails) {
        char* p = malloc(8);
        strcpy(p, j->name);
        *payload = p;
        return j->fails;
    }
    j->result = j->ms * 10;
    return 0;
}

static job* new_job(const char* name, int64_t ms, uint32_t fails) {
    job* j = calloc(1, sizeof *j);
    j->name = name;
    j->ms = ms;
    j->fails = fails;
    return j;
}

/* ── (a) join order ── */

static void order_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    job* a = new_job("A", 30, 0);
    job* b = new_job("B", 10, 0);
    byn_task* list = NULL;
    byn_scope_spawn_task(&s, &a->task, worker, a, false, &list);
    byn_scope_spawn_task(&s, &b->task, worker, b, false, &list);
    note_status("join-A", byn_task_join(&a->task));
    if (a->result != 300) fail("A's result is not stored before its join returns");
    byn_task_release(&a->task);
    if (list != &b->task || b->task.prev || b->task.next) fail("release did not unlink the joined task");
    note_status("join-B", byn_task_join(&b->task));
    if (b->result != 100) fail("B's result is not stored before its join returns");
    byn_task_release(&b->task);
    if (list) fail("release left the list non-empty");
    note_status("exit", byn_scope_exit(&s, false));
    byn_task_free_all(&list);
    if (list) fail("free_all left the list non-empty");
}

/* ── (b) default policy, (c) collect ── */

static int collect_mode;

static void failure_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    job* a = new_job("A", 10, 42);
    job* b = new_job("B", 50, 0);
    byn_task* list = NULL;
    byn_scope_spawn_task(&s, &b->task, worker, b, collect_mode, &list);
    byn_scope_spawn_task(&s, &a->task, worker, a, collect_mode, &list);
    uint32_t jb = byn_task_join(&b->task);
    note_status("join-B", jb);
    if (jb == 0) {
        uint32_t ja = byn_task_join(&a->task);
        note_status("join-A", ja);
        if (!a->task.payload || strcmp(a->task.payload, "A") != 0) fail("the collected failure lost its payload");
        if (b->result != 500) fail("B's result is missing");
    } else if (a->task.payload) {
        fail("the default policy kept the payload in the task");
    }
    uint32_t st = byn_scope_exit(&s, jb != 0);
    note_status("exit", st);
    if (st == 42) {
        if (!s.payload || strcmp(s.payload, "A") != 0) fail("the scope's failure lost its payload");
        free(s.payload);
    }
    byn_task_free_all(&list);
}

/* ── (d) cancel pending ── */

static void pending_main(void* p) {
    (void)p;
    byn_scope outer;
    byn_scope_open(&outer, 0);
    job* a = new_job("A", 40, 0);
    byn_task* list = NULL;
    byn_scope_spawn_task(&outer, &a->task, worker, a, false, &list);
    byn_scope_cancel(&outer);
    note_status("join-A", byn_task_join(&a->task));
    byn_task_release(&a->task);
    if (list != &a->task) fail("release freed a task whose child still runs");
    note_status("exit", byn_scope_exit(&outer, true));
    byn_task_free_all(&list);
}

static void run(const char* label, byn_fiber_fn* fn) {
    fake_now = 0;
    byn_sched_spawn(fn, NULL);
    byn_sched_run();
    flush(label);
}

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);
    run("order", order_main);
    collect_mode = 0;
    run("default-policy", failure_main);
    collect_mode = 1;
    run("collect", failure_main);
    run("pending", pending_main);
    if (!failed) printf("ok\n");
    return failed;
}

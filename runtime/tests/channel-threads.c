/* Channels across workers (spec 027 T212, plan P5): (a) three senders on workers 1-3 into capacity 2, one receiver on
 * worker 0: every item arrives once, each sender's in its order, and the receive ends with null after the last
 * sender's drop; (b) a sender on worker 0 into a receiver on worker 1, capacity 1, both sides parking; (c) the
 * receiver's drop on worker 0 wakes senders parked on workers 1 and 2 to fail with the closed code; (d) a receiver
 * parked on worker 1 canceled by id leaves the channel, and a later send is buffered; (e) 200 rounds of a sender parked
 * on worker 1 settled by a receive on worker 0 while a cancel by id reaches it: every send that returned 0 was
 * received, and none that was canceled was. POSIX only (no worker threads beyond 0 on Windows yet). Prints one line
 * per scene, then "ok", else failed checks. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

#define CLOSED 99u

static int failed;

static void fail(const char* what) {
    printf("FAIL %s\n", what);
    failed = 1;
}

static int64_t load(int64_t* p) {
    return __atomic_load_n(p, __ATOMIC_SEQ_CST);
}

static void bump(int64_t* p) {
    __atomic_add_fetch(p, 1, __ATOMIC_SEQ_CST);
}

static void wait_count(int64_t* p, int64_t n) {
    for (int i = 0; i < 20000 && load(p) < n; i++) byn_sched_sleep(1000000);
    if (load(p) < n) fail("a wait timed out");
}

/* ── (a) fan-in ── */

#define PER 1000

typedef struct sender_args {
    byn_channel* ch;
    int64_t who;
    int64_t* done;
} sender_args;

static void sender_main(void* p) {
    sender_args* a = p;
    for (int64_t i = 0; i < PER; i++) {
        int64_t v = a->who * 1000000 + i;
        if (byn_channel_send(a->ch, &v, CLOSED) != 0) fail("a send failed");
    }
    byn_channel_sender_drop(a->ch);
    bump(a->done);
}

static void scene_a(void) {
    byn_channel* ch = byn_channel_open(2, sizeof(int64_t), "t", 1);
    byn_channel_share(ch);
    byn_channel_share(ch);
    static int64_t done;
    static sender_args args[3];
    for (int i = 0; i < 3; i++) {
        args[i] = (sender_args){ch, i + 1, &done};
        byn_worker_spawn(byn_worker_io(i + 1), sender_main, &args[i]);
    }
    int64_t next[4] = {0, 0, 0, 0}, total = 0;
    int ordered = 1, once = 1;
    for (;;) {
        int64_t v;
        bool got;
        if (byn_channel_receive(ch, &v, &got) != 0) fail("receive canceled");
        if (!got) break;
        int64_t who = v / 1000000, i = v % 1000000;
        if (who < 1 || who > 3) once = 0;
        else if (i != next[who]++) ordered = 0;
        total++;
    }
    for (int i = 1; i <= 3; i++) once &= next[i] == PER;
    byn_channel_receiver_drop(ch, NULL);
    wait_count(&done, 3);
    printf("fan-in items:%lld each-once:%d per-sender-order:%d\n", (long long)total, once, ordered);
}

/* ── (b) fan-out to another worker ── */

static int64_t b_total, b_ordered = 1, b_done;

static void receiver_main(void* p) {
    byn_channel* ch = p;
    int64_t expect = 0;
    for (;;) {
        int64_t v;
        bool got;
        if (byn_channel_receive(ch, &v, &got) != 0) fail("remote receive canceled");
        if (!got) break;
        if (v != expect++) b_ordered = 0;
        b_total++;
        if (v % 97 == 0) byn_sched_sleep(100000); /* so the sender parks on the full channel too */
    }
    byn_channel_receiver_drop(ch, NULL);
    bump(&b_done);
}

static void scene_b(void) {
    byn_channel* ch = byn_channel_open(1, sizeof(int64_t), "t", 1);
    byn_worker_spawn(byn_worker_io(1), receiver_main, ch);
    for (int64_t i = 0; i < PER; i++)
        if (byn_channel_send(ch, &i, CLOSED) != 0) fail("send to a remote receiver failed");
    byn_channel_sender_drop(ch);
    wait_count(&b_done, 1);
    printf("to-worker items:%lld order:%lld\n", (long long)b_total, (long long)b_ordered);
}

/* ── (c) the receiver's drop closes remote parked senders ── */

static int64_t c_parking, c_done;
static uint32_t c_status[2];

typedef struct one_send {
    byn_channel* ch;
    int k;
} one_send;

static void parked_sender(void* p) {
    one_send* a = p;
    int64_t v = 7;
    bump(&c_parking);
    c_status[a->k] = byn_channel_send(a->ch, &v, CLOSED);
    byn_channel_sender_drop(a->ch);
    bump(&c_done);
}

static int64_t dropped_items;

static void drop_item(void* item) {
    (void)item;
    dropped_items++;
}

static void scene_c(void) {
    byn_channel* ch = byn_channel_open(1, sizeof(int64_t), "t", 1);
    int64_t v = 1;
    byn_channel_send(ch, &v, CLOSED); /* full */
    byn_channel_share(ch);
    byn_channel_share(ch);
    static one_send a[2];
    for (int k = 0; k < 2; k++) {
        a[k] = (one_send){ch, k};
        byn_worker_spawn(byn_worker_io(k + 1), parked_sender, &a[k]);
    }
    wait_count(&c_parking, 2);
    byn_sched_sleep(20000000); /* both parked by now */
    byn_channel_receiver_drop(ch, drop_item);
    wait_count(&c_done, 2);
    byn_channel_sender_drop(ch);
    printf("closed senders:%u %u dropped-items:%lld\n", c_status[0], c_status[1], (long long)dropped_items);
}

/* ── (d) a parked remote receiver canceled by id ── */

static int64_t d_started, d_done;
static uint32_t d_status;

static void cancel_receiver(void* p) {
    byn_channel* ch = p;
    int64_t v;
    bool got;
    bump(&d_started);
    d_status = byn_channel_receive(ch, &v, &got);
    bump(&d_done);
}

static void scene_d(void) {
    byn_channel* ch = byn_channel_open(2, sizeof(int64_t), "t", 1);
    byn_scope s;
    byn_scope_open(&s, 0);
    uint64_t id = byn_worker_spawn(byn_worker_io(1), cancel_receiver, ch);
    wait_count(&d_started, 1);
    byn_sched_sleep(20000000);
    byn_scope_cancel_child(&s, byn_worker_io(1), id);
    wait_count(&d_done, 1);
    int64_t v = 5;
    uint32_t st = byn_channel_send(ch, &v, CLOSED);
    printf("cancel receive:%s send-after:%u buffered:%lld\n", d_status == BYN_STATUS_CANCELED ? "canceled" : "not-canceled",
           st, (long long)byn_channel_count(ch));
    byn_scope_exit(&s, false);
    byn_channel_sender_drop(ch);
    byn_channel_receiver_drop(ch, NULL);
}

/* ── (e) settle racing a cancel ── */

static int64_t e_parking, e_done;
static uint32_t e_status;

static void race_sender(void* p) {
    byn_channel* ch = p;
    int64_t v = 42;
    bump(&e_parking);
    e_status = byn_channel_send(ch, &v, CLOSED);
    bump(&e_done);
}

static void scene_e(void) {
    int consistent = 1, sent = 0, canceled = 0;
    for (int r = 0; r < 200; r++) {
        byn_channel* ch = byn_channel_open(1, sizeof(int64_t), "t", 1);
        int64_t v = 1;
        byn_channel_send(ch, &v, CLOSED); /* full: the racer parks */
        byn_scope s;
        byn_scope_open(&s, 0);
        uint64_t id = byn_worker_spawn(byn_worker_io(1), race_sender, ch);
        wait_count(&e_parking, r + 1);
        for (int i = 0; i < r % 5; i++) byn_sched_yield();
        bool got;
        if (r % 2) { /* odd rounds: the cancel is posted first, and has 0-2 ms to arrive before the receive */
            byn_scope_cancel_child(&s, byn_worker_io(1), id);
            if (r % 3) byn_sched_sleep((r % 3) * 1000000);
        }
        byn_channel_receive(ch, &v, &got); /* frees a slot: settles the parked sender if it is still there */
        if (r % 2 == 0) byn_scope_cancel_child(&s, byn_worker_io(1), id);
        wait_count(&e_done, r + 1);
        int64_t left = byn_channel_count(ch); /* the racer's item, if it went in */
        if (e_status == 0) {
            sent++;
            consistent &= left == 1;
        } else {
            canceled++;
            consistent &= e_status == BYN_STATUS_CANCELED && left == 0;
        }
        byn_scope_exit(&s, false);
        byn_channel_sender_drop(ch);
        byn_channel_receiver_drop(ch, NULL);
    }
    printf("race rounds:200 consistent:%d\n", consistent);
    fprintf(stderr, "race sent:%d canceled:%d\n", sent, canceled);
}

static void driver(void* p) {
    (void)p;
    scene_a();
    scene_b();
    scene_c();
    scene_d();
    scene_e();
}

int main(void) {
    byn_worker_start(4, 0, 64);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    if (byn_worker_threads() != 0) fail("threads left after the stop");
    if (!failed) printf("ok\n");
    return failed;
}

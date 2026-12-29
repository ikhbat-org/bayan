/* Channels (spec 027 T85), on a fake clock: (a) three senders made with share() and one receiver over capacity 2:
 * every item arrives once, in each sender's order, the channel never holds more than 2, and receive returns null only
 * after all three are dropped; (b) a send after the receiver is gone fails closed, and so does a sender parked when it
 * goes, while the buffered items are handed to drop_item; (c) a parked send and a parked receive unwind on cancel with
 * nothing sent or taken; (d) close() of one sender of two leaves the receiver waiting for the other; (e) parked
 * senders are served in the order they parked; (f) a sender whose item a receive took just before a cancel reports it
 * sent; (g) a full channel parks the sender until a receive; (h) a buffered item's destructor drops the last sender,
 * and the channel survives its own drop loop; (i) try_send (callbacks rule 22) queues outside a fiber, refuses a full
 * channel, wakes a parked receiver without parking itself, and fails closed once the receiver is gone. Prints the traces, then "ok", else one line per failed
 * check. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

static int failed;
static char trace[1024];
static size_t tlen;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

static void note(const char* s) {
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s);
}

static void notef(const char* fmt, long long v) {
    char b[48];
    snprintf(b, sizeof b, fmt, v);
    note(b);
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

#define MS 1000000
#define CLOSED 9 /* the stand-in for the program's ChannelError.closed code */

/* ── (a) three senders ── */

static byn_channel* ch;
static int64_t max_count;

typedef struct {
    int64_t id;
} sender_args;

static void sender_main(void* p) {
    sender_args* a = p;
    for (int64_t i = 0; i < 5; i++) {
        int64_t v = a->id * 100 + i;
        if (byn_channel_send(ch, &v, CLOSED) != 0) fail("a send failed");
        if (byn_channel_count(ch) > max_count) max_count = byn_channel_count(ch);
        if (i % 2) byn_sched_yield();
    }
    byn_channel_sender_drop(ch);
}

static void receiver_main(void* p) {
    (void)p;
    int64_t last[4] = {-1, -1, -1, -1}, n = 0;
    int seen[4][5] = {{0}};
    for (;;) {
        int64_t v;
        bool got;
        if (byn_channel_receive(ch, &v, &got) != 0) fail("a receive was canceled");
        if (!got) break;
        int64_t id = v / 100, i = v % 100;
        if (id < 1 || id > 3 || i < 0 || i > 4 || seen[id][i]++) fail("an item arrived twice or was invented");
        else if (i <= last[id]) fail("a sender's items arrived out of order");
        else last[id] = i;
        n++;
    }
    notef("received:%lld", n);
    for (int id = 1; id <= 3; id++)
        for (int i = 0; i < 5; i++)
            if (!seen[id][i]) fail("an item was lost");
    byn_channel_receiver_drop(ch, NULL);
}

static void three_senders(void) {
    static sender_args a[3] = {{1}, {2}, {3}};
    ch = byn_channel_open(2, sizeof(int64_t), __FILE__, __LINE__);
    byn_channel_share(ch);
    byn_channel_share(ch);
    byn_sched_spawn(receiver_main, NULL);
    for (int i = 0; i < 3; i++) byn_sched_spawn(sender_main, &a[i]);
    byn_sched_run();
    notef("max-buffered:%lld", max_count);
    flush("three-senders");
}

/* ── (b) closed ── */

static int dropped;
static void drop_item(void* item) {
    dropped += (int)*(int64_t*)item;
}

static void parked_sender(void* p) {
    (void)p;
    int64_t v = 3;
    uint32_t st = byn_channel_send(ch, &v, CLOSED);
    notef("parked-send:%lld", st);
    v = 4;
    notef("later-send:%lld", byn_channel_send(ch, &v, CLOSED));
    byn_channel_sender_drop(ch);
}

static void dropper(void* p) {
    (void)p;
    byn_sched_sleep(10 * MS);
    note("receiver-drops");
    byn_channel_receiver_drop(ch, drop_item);
}

static void closed(void) {
    ch = byn_channel_open(2, sizeof(int64_t), __FILE__, __LINE__);
    int64_t v = 1;
    byn_channel_send(ch, &v, CLOSED);
    v = 2;
    byn_channel_send(ch, &v, CLOSED);
    byn_sched_spawn(parked_sender, NULL);
    byn_sched_spawn(dropper, NULL);
    byn_channel_share(ch); /* the sender the spawned fiber drops; the outer one drops below */
    byn_sched_run();
    notef("dropped-sum:%lld", dropped);
    byn_channel_sender_drop(ch); /* frees the channel: no sender, no receiver */
    flush("closed");
}

/* ── (c) cancel while parked ── */

static uint32_t cancel_sender(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int64_t v = 7;
    uint32_t st = byn_channel_send(ch, &v, CLOSED);
    note(st == BYN_STATUS_CANCELED ? "send-canceled" : "send-not-canceled");
    return st;
}

static uint32_t cancel_receiver(void* arg, void** payload) {
    (void)payload;
    byn_channel* rc = arg;
    int64_t v;
    bool got = true;
    uint32_t st = byn_channel_receive(rc, &v, &got);
    note(st == BYN_STATUS_CANCELED && !got ? "receive-canceled" : "receive-not-canceled");
    return st;
}

static uint32_t failing(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    byn_sched_sleep(10 * MS);
    return 42;
}

static void cancel_main(void* p) {
    byn_channel* rc = p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, cancel_sender, NULL);
    byn_scope_spawn(&s, cancel_receiver, rc);
    byn_scope_spawn(&s, failing, NULL);
    notef("exit:%lld", byn_scope_exit(&s, false));
    notef("buffered:%lld", byn_channel_count(ch));
    int64_t v;
    bool got;
    byn_channel_receive(ch, &v, &got);
    notef("kept:%lld", v);
    byn_channel_sender_drop(rc);
    byn_channel_receive(rc, &v, &got);
    note(got ? "rc-item" : "rc-null");
}

static void canceled(void) {
    ch = byn_channel_open(1, sizeof(int64_t), __FILE__, __LINE__);
    int64_t v = 5;
    byn_channel_send(ch, &v, CLOSED);
    byn_channel* rc = byn_channel_open(1, sizeof(int64_t), __FILE__, __LINE__);
    byn_sched_spawn(cancel_main, rc);
    byn_sched_run();
    byn_channel_receiver_drop(rc, NULL);
    byn_channel_sender_drop(ch);
    byn_channel_receiver_drop(ch, NULL);
    flush("cancel");
}

/* ── (d) close one of two ── */

static void closer(void* p) {
    (void)p;
    note("close-first");
    byn_channel_sender_drop(ch);
}

static void late_sender(void* p) {
    (void)p;
    byn_sched_sleep(20 * MS);
    int64_t v = 11;
    byn_channel_send(ch, &v, CLOSED);
    note("second-sends");
    byn_sched_sleep(10 * MS); /* the receiver parks on the empty channel */
    note("second-drops");
    byn_channel_sender_drop(ch);
}

static void close_receiver(void* p) {
    (void)p;
    int64_t v;
    bool got;
    for (;;) {
        byn_channel_receive(ch, &v, &got);
        if (!got) break;
        char b[48];
        snprintf(b, sizeof b, "got:%lld@%lld", (long long)v, (long long)(fake_now / MS));
        note(b);
    }
    notef("null@%lld", fake_now / MS);
    byn_channel_receiver_drop(ch, NULL);
}

static void close_one(void) {
    fake_now = 0;
    ch = byn_channel_open(4, sizeof(int64_t), __FILE__, __LINE__);
    byn_channel_share(ch);
    byn_sched_spawn(close_receiver, NULL);
    byn_sched_spawn(closer, NULL);
    byn_sched_spawn(late_sender, NULL);
    byn_sched_run();
    flush("close-one");
}

/* ── (e) FIFO of parked senders, (g) parking on full ── */

static void named_sender(void* p) {
    int64_t v = (int64_t)(intptr_t)p;
    notef("park:%lld", v);
    byn_channel_send(ch, &v, CLOSED);
    notef("sent:%lld", v);
    byn_channel_sender_drop(ch);
}

static void slow_receiver(void* p) {
    (void)p;
    int64_t v;
    bool got;
    byn_sched_yield(); /* every sender parks first */
    for (;;) {
        byn_channel_receive(ch, &v, &got);
        if (!got) break;
        notef("recv:%lld", v);
    }
    byn_channel_receiver_drop(ch, NULL);
}

static void fifo(void) {
    ch = byn_channel_open(1, sizeof(int64_t), __FILE__, __LINE__);
    int64_t v = 0;
    byn_channel_send(ch, &v, CLOSED);
    byn_channel_share(ch);
    byn_channel_share(ch);
    byn_channel_share(ch);
    byn_channel_sender_drop(ch); /* the opener's: three senders remain */
    byn_sched_spawn(slow_receiver, NULL);
    for (intptr_t i = 1; i <= 3; i++) byn_sched_spawn(named_sender, (void*)i);
    byn_sched_run();
    flush("fifo");
}

/* ── (f) handed off, then canceled ── */

static byn_scope* race_scope;

static uint32_t race_sender(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int64_t v = 21;
    uint32_t st = byn_channel_send(ch, &v, CLOSED);
    notef("race-send:%lld", st == BYN_STATUS_CANCELED ? -1 : (long long)st);
    return BYN_STATUS_CANCELED;
}

static void race_owner(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    race_scope = &s;
    byn_scope_spawn(&s, race_sender, NULL);
    byn_scope_exit(&s, false);
}

static void race_receiver(void* p) {
    (void)p;
    int64_t v;
    bool got;
    byn_sched_yield(); /* the sender parks */
    byn_channel_receive(ch, &v, &got); /* takes 20 and moves 21 in, waking the sender */
    byn_scope_cancel(race_scope); /* before the sender runs */
    byn_channel_receive(ch, &v, &got);
    notef("race-recv:%lld", v);
}

static void race(void) {
    ch = byn_channel_open(1, sizeof(int64_t), __FILE__, __LINE__);
    int64_t v = 20;
    byn_channel_send(ch, &v, CLOSED);
    byn_sched_spawn(race_owner, NULL);
    byn_sched_spawn(race_receiver, NULL);
    byn_sched_run();
    byn_channel_sender_drop(ch);
    byn_channel_receiver_drop(ch, NULL);
    flush("handoff-then-cancel");
}

/* ── (h) a buffered item's destructor drops the last sender ── */

static int last_sender_drops;

static void drop_last_sender(void* item) {
    (void)item;
    last_sender_drops++;
    byn_channel_sender_drop(ch); /* the last sender: the channel must outlive its own drop loop */
}

static void destructor_drops_last_sender(void) {
    ch = byn_channel_open(1, sizeof(int64_t), __FILE__, __LINE__);
    int64_t v = 8;
    byn_channel_send(ch, &v, CLOSED);
    byn_channel_receiver_drop(ch, drop_last_sender);
    notef("destructor-dropped:%lld", last_sender_drops);
}

/* ── (i) try_send ── */

static void try_receiver(void* p) {
    (void)p;
    int64_t v;
    bool got;
    byn_channel_receive(ch, &v, &got);
    notef("recv:%lld", v);
    byn_channel_receive(ch, &v, &got); /* parks on the empty channel */
    notef("recv:%lld", v);
}

static void try_sender(void* p) {
    (void)p;
    bool queued;
    byn_sched_yield(); /* the receiver takes 1 and parks */
    int64_t v = 3;
    uint32_t st = byn_channel_try_send(ch, &v, CLOSED, &queued);
    notef("woke:%lld", (long long)(st == 0 && queued));
}

static void try_send(void) {
    ch = byn_channel_open(1, sizeof(int64_t), __FILE__, __LINE__);
    bool queued;
    int64_t v = 1;
    uint32_t st = byn_channel_try_send(ch, &v, CLOSED, &queued); /* no fiber runs */
    notef("queued:%lld", (long long)(st == 0 && queued));
    v = 2;
    bool room = true;
    if (byn_channel_try_room(ch, CLOSED, &room) != 0 || room) fail("try-send: a full channel has room");
    st = byn_channel_try_send(ch, &v, CLOSED, &queued);
    notef("full:%lld", (long long)(st == 0 && !queued));
    notef("count:%lld", byn_channel_count(ch));
    byn_sched_spawn(try_receiver, NULL);
    byn_sched_spawn(try_sender, NULL);
    byn_sched_run();
    if (byn_channel_try_room(ch, CLOSED, &room) != 0 || !room) fail("try-send: an empty channel has no room");
    byn_channel_receiver_drop(ch, NULL);
    if (byn_channel_try_room(ch, CLOSED, &room) != CLOSED || room) fail("try-send: room with the receiver gone");
    st = byn_channel_try_send(ch, &v, CLOSED, &queued);
    notef("closed:%lld", (long long)st);
    byn_channel_sender_drop(ch);
    flush("try-send");
}

int main(void) {
    byn_sched_set_clock(fake_clock, fake_wait);
    three_senders();
    closed();
    canceled();
    close_one();
    fifo();
    race();
    destructor_drops_last_sender();
    flush("destructor-drops-last-sender");
    try_send();
    if (!failed) printf("ok\n");
    return failed;
}

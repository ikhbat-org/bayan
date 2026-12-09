/* The debug ownership table from four workers at once (review 2026-12-10 of spec 027 phase 2 wave 1; T206's inventory
 * gives `byn_own_table` a runtime lock). A fiber on each of I/O workers 0-3 claims 20000 storages of its own, rekeys
 * them, then drops them, 10 rounds. Unlocked, a table grown by one worker while another probes it is freed under it:
 * heap corruption, or a "second owner" panic for a storage nobody else claimed. With the lock each round ends with
 * every storage free to claim again. POSIX only (worker threads). Prints one line, then "ok". */
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define N 20000
#define ROUNDS 10

static int64_t done;

static void owner(void* p) {
    char* base = malloc(2 * N);
    if (!base) _exit(2);
    for (int round = 0; round < ROUNDS; round++) {
        for (int i = 0; i < N; i++) byn_own_claim(base + i, p, "T", "own-threads.c", 1);
        for (int i = 0; i < N; i++) byn_own_rekey(base + i, base + N + i);
        for (int i = 0; i < N; i++) byn_own_drop(base + N + i, p);
    }
    free(base);
    __atomic_add_fetch(&done, 1, __ATOMIC_SEQ_CST);
}

static void driver(void* p) {
    (void)p;
    for (int k = 1; k < 4; k++) byn_worker_spawn(byn_worker_io(k), owner, (void*)(intptr_t)(k + 1));
    owner((void*)(intptr_t)1);
    while (__atomic_load_n(&done, __ATOMIC_SEQ_CST) < 4) byn_sched_sleep(1000000);
}

int main(void) {
    alarm(120);
    byn_worker_start(4, 0, 0);
    byn_sched_spawn(driver, NULL);
    byn_sched_run();
    byn_worker_stop();
    printf("own workers:4 rounds:%d owners-done:%lld\n", ROUNDS, (long long)__atomic_load_n(&done, __ATOMIC_SEQ_CST));
    printf("ok\n");
    return 0;
}

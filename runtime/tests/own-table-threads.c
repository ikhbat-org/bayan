/* The ownership table of a debug build from every worker: eight threads claim, rekey and release storage of their own at
 * once, so the shared table grows and shifts under each of them. Every thread's kept storage must still be owned at the
 * end: a claim of it by a second place panics, which each thread checks by dropping it with the right place and claiming
 * it again. Without the lock an entry was lost or the table was freed while another thread read it. Plain threads, so
 * ThreadSanitizer sees every access. POSIX only (pthread). Prints "ok"; a lost or stolen entry panics or crashes. */
#include "bayan-rt.h"
#include <pthread.h>
#include <stdio.h>

#define THREADS 8
#define BLOCKS 20000

static char storage[THREADS][BLOCKS], moved[THREADS][BLOCKS], place[THREADS][2];

static void* worker(void* p) {
    int t = (int)(intptr_t)p;
    for (int i = 0; i < BLOCKS; i++) {
        byn_own_claim(&storage[t][i], &place[t][0], "List", "own.byn", 1);
        if (i % 2) byn_own_release(&storage[t][i]);
        else if (i % 4) byn_own_rekey(&storage[t][i], &moved[t][i]);
    }
    for (int i = 0; i < BLOCKS; i++) {
        const void* s = i % 2 || i % 4 == 0 ? &storage[t][i] : &moved[t][i];
        byn_own_drop(s, &place[t][0]);
        byn_own_claim(s, &place[t][1], "List", "own.byn", 2); /* panics if the drop missed the entry */
        byn_own_drop(s, &place[t][1]);
    }
    return NULL;
}

int main(void) {
    pthread_t th[THREADS];
    for (int t = 0; t < THREADS; t++) pthread_create(&th[t], NULL, worker, (void*)(intptr_t)t);
    for (int t = 0; t < THREADS; t++) pthread_join(th[t], NULL);
    puts("ok");
    return 0;
}

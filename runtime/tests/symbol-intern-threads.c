/* Symbol.intern from every worker (spec 027 T215, plan P8): after byn_sym_init interned 3 literals, eight threads intern
 * 5000 overlapping texts each, every thread in its own order, while reading byn_sym_text of the ids they hold (so reads
 * race the table's growth). Every text gets one id on every thread, distinct texts get distinct ids, each id's text reads
 * back, and the literals keep theirs. Plain threads, so ThreadSanitizer sees every access (T260). POSIX only (pthread).
 * Prints the counts, then "ok", else failed checks. */
#include "bayan-rt.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define THREADS 8
#define TEXTS 5000

static uint32_t ids[THREADS][TEXTS];
static char texts[TEXTS][16];
static int read_bad[THREADS];

static byn_str S(const char* s) {
    return (byn_str){(const uint8_t*)s, (int64_t)strlen(s)};
}

static void* worker(void* p) {
    int t = (int)(intptr_t)p;
    for (int k = 0; k < TEXTS; k++) {
        /* thread t walks the texts from its own offset, every other thread backwards */
        int i = t % 2 ? (TEXTS - 1 - (k + t * 613) % TEXTS) : (k + t * 613) % TEXTS;
        ids[t][i] = byn_sym_intern(S(texts[i])).id;
        int j = (k * 7 + t) % (k + 1); /* an id this thread interned earlier: read its text while the table grows */
        int back = t % 2 ? (TEXTS - 1 - (j + t * 613) % TEXTS) : (j + t * 613) % TEXTS;
        byn_str got = byn_sym_text((byn_sym){ids[t][back]});
        if (got.len != (int64_t)strlen(texts[back]) || memcmp(got.ptr, texts[back], (size_t)got.len) != 0) read_bad[t]++;
    }
    return NULL;
}

int main(void) {
    byn_str lits[3] = {S("alpha"), S("beta"), S("s17")};
    byn_sym_init(lits, 3);
    for (int i = 0; i < TEXTS; i++) snprintf(texts[i], sizeof texts[i], "s%d", i);
    pthread_t th[THREADS];
    for (int t = 0; t < THREADS; t++) pthread_create(&th[t], NULL, worker, (void*)(intptr_t)t);
    for (int t = 0; t < THREADS; t++) pthread_join(th[t], NULL);
    int equal = 1, distinct = 1, text_ok = 1, reads_ok = 1;
    static unsigned char seen[TEXTS + 3];
    for (int i = 0; i < TEXTS; i++) {
        for (int t = 1; t < THREADS; t++) equal &= ids[t][i] == ids[0][i];
        uint32_t id = ids[0][i];
        if (id >= TEXTS + 3 || seen[id]++) distinct = 0;
        byn_str got = byn_sym_text((byn_sym){id});
        text_ok &= got.len == (int64_t)strlen(texts[i]) && memcmp(got.ptr, texts[i], (size_t)got.len) == 0;
    }
    for (int t = 0; t < THREADS; t++) reads_ok &= read_bad[t] == 0;
    int lits_ok = byn_sym_intern(S("alpha")).id == 0 && byn_sym_intern(S("beta")).id == 1 && ids[0][17] == 2;
    printf("threads:%d texts:%d equal:%d distinct:%d text-ok:%d reads-ok:%d literals-kept:%d\n", THREADS, TEXTS, equal,
           distinct, text_ok, reads_ok, lits_ok);
    int ok = equal && distinct && text_ok && reads_ok && lits_ok;
    if (ok) printf("ok\n");
    return !ok;
}

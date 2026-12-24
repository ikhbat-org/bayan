/* `byn_io_run_with` from several threads at once: no child inherits a pipe end of another run, every timed child has its
 * own entry in the list of groups, and a run that feeds a child which does not read cannot end the process by SIGPIPE.
 * Run as `<self> fds <n>`, it is the child: it prints how many descriptors past `n` it was given. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "bayan-rt.h"
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define S(x) ((byn_str){(const uint8_t*)(x), (int64_t)strlen(x)})
#define THREADS 8
#define ROUNDS 60

static const char* self;
static char baseline[16];
static int leaked[THREADS], failed[THREADS];
static uint8_t* big;

/* Descriptors that a started program would be given. */
static int inheritable(void) {
    int n = 0;
    for (int fd = 3; fd < 256; fd++) {
        int flags = fcntl(fd, F_GETFD);
        if (flags >= 0 && !(flags & FD_CLOEXEC)) n++;
    }
    return n;
}

static void* fds_run(void* arg) {
    int t = (int)(intptr_t)arg;
    for (int i = 0; i < ROUNDS; i++) {
        byn_str args[2] = {S("fds"), S(baseline)};
        byn_process out = {0};
        /* half the threads start timed children: on Linux those are forked, the others go through posix_spawn */
        uint32_t r = byn_io_run_with(S(self), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, t % 2 ? 60000 : -1, &out, NULL, &byn_general);
        if (r != 0) failed[t]++;
        else if (out.out.len < 1 || out.out.ptr[0] != '0') leaked[t]++;
    }
    return NULL;
}

static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t opened = PTHREAD_COND_INITIALIZER;
static bool go;

static void* timed_run(void* arg) {
    int t = (int)(intptr_t)arg;
    pthread_mutex_lock(&gate);
    while (!go) pthread_cond_wait(&opened, &gate);
    pthread_mutex_unlock(&gate);
    byn_str args[2] = {S("-c"), S("sleep 1")};
    byn_process out = {0};
    if (byn_io_run_with(S("/bin/sh"), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, 60000, &out, NULL, &byn_general) != 0) failed[t]++;
    return NULL;
}

static void* feed_run(void* arg) {
    int t = (int)(intptr_t)arg;
    for (int i = 0; i < ROUNDS; i++) {
        byn_str args[2] = {S("-c"), S("exec 0<&-; exit 0")};
        byn_process out = {0};
        if (byn_io_run_with(S("/bin/sh"), args, 2, NULL, big, 1 << 20, NULL, NULL, NULL, 0, -1, &out, NULL, &byn_general) != 0) failed[t]++;
    }
    return NULL;
}

static int total(int* counts) {
    int n = 0;
    for (int i = 0; i < THREADS; i++) {
        n += counts[i];
        counts[i] = 0;
    }
    return n;
}

static void start(pthread_t* ids, void* (*body)(void*)) {
    for (int i = 0; i < THREADS; i++)
        if (pthread_create(&ids[i], NULL, body, (void*)(intptr_t)i) != 0) exit(2);
}

static void join(pthread_t* ids) {
    for (int i = 0; i < THREADS; i++) pthread_join(ids[i], NULL);
}

int main(int argc, char** argv) {
    if (argc == 3 && strcmp(argv[1], "fds") == 0) {
        printf("%d\n", inheritable() - atoi(argv[2]));
        return 0;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    self = argv[0];
    snprintf(baseline, sizeof baseline, "%d", inheritable());
    pthread_t ids[THREADS];

    start(ids, fds_run);
    join(ids);
    int bad = total(failed), given = total(leaked);
    printf("pipes: failed %d inherited %d\n", bad, given);

    start(ids, timed_run);
    pthread_mutex_lock(&gate);
    go = true;
    pthread_cond_broadcast(&opened);
    pthread_mutex_unlock(&gate);
    struct timespec half = {0, 500000000};
    nanosleep(&half, NULL);
    int listed = byn_rt_interrupt_groups();
    join(ids);
    printf("groups: failed %d listed %d left %d\n", total(failed), listed, byn_rt_interrupt_groups());

    big = calloc(1, 1 << 20);
    if (!big) return 2;
    start(ids, feed_run);
    join(ids);
    printf("input: failed %d\n", total(failed));
    return 0;
}

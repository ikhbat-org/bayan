/* `byn_io_run_with` from several threads at once: no child inherits a pipe end of another run, every timed child has its
 * own entry in the list of groups, and a run that feeds a child which does not read cannot end the process by SIGPIPE. Then:
 * a child started by a thread that blocks every signal (as worker threads do) can still be ended by one; a process without
 * standard streams still captures its child's; and an interrupt leaves no timed child behind while threads start more.
 * Run as `<self> fds <n>`, it is the child: it prints how many descriptors past `n` it was given. */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "bayan-rt.h"
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define S(x) ((byn_str){(const uint8_t*)(x), (int64_t)strlen(x)})
#define THREADS 12
#define ROUNDS 30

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

static void freed(byn_process* out) {
    byn_release(&byn_general, (void*)out->out.ptr);
    byn_release(&byn_general, (void*)out->err.ptr);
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
        freed(&out);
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
    freed(&out);
    return NULL;
}

static void* feed_run(void* arg) {
    int t = (int)(intptr_t)arg;
    for (int i = 0; i < ROUNDS; i++) {
        byn_str args[2] = {S("-c"), S("exec 0<&-; exit 0")};
        byn_process out = {0};
        if (byn_io_run_with(S("/bin/sh"), args, 2, NULL, big, 1 << 20, NULL, NULL, NULL, 0, -1, &out, NULL, &byn_general) != 0) failed[t]++;
        freed(&out);
    }
    return NULL;
}

/* `Io.read` and `Io.write` in a loop: their descriptors are not given to the children started meanwhile. */
static bool reading;
static void* files_run(void* arg) {
    byn_str path = {(const uint8_t*)arg, (int64_t)strlen(arg)};
    while (__atomic_load_n(&reading, __ATOMIC_SEQ_CST)) {
        uint8_t* text = NULL;
        int64_t n = 0;
        if (byn_io_write_file(path, big, 1 << 20) != 0 || byn_io_read(path, &text, &n, &byn_general) != 0 || n != 1 << 20) exit(2);
        byn_release(&byn_general, text);
    }
    return NULL;
}

static void* masked_run(void* arg) {
    (void)arg;
    sigset_t all;
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, NULL);
    for (int i = 0; i < 2; i++) {
        byn_str args[2] = {S("-c"), S("kill -TERM $$; echo survived")};
        byn_process out = {0};
        int64_t sig = 0;
        if (byn_io_run_with(S("/bin/sh"), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, i ? 60000 : -1, &out, &sig, &byn_general) != BYN_IO_SIGNALED || sig != SIGTERM)
            leaked[0]++;
        freed(&out);
    }
    return NULL;
}

/* Starts one timed child after another; each adds its id to the file `arg`. */
static void* endless_run(void* arg) {
    char script[512];
    snprintf(script, sizeof script, "echo $$ >> '%s'; exec sleep 30", (const char*)arg);
    for (;;) {
        byn_str args[2] = {S("-c"), S(script)};
        byn_process out = {0};
        byn_io_run_with(S("/bin/sh"), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, 60000, &out, NULL, &byn_general);
        freed(&out);
    }
    return NULL;
}

/* One child ignores SIGINT, so the handler stays busy while the other threads' children end and new ones would start. */
static void* stubborn_run(void* arg) {
    (void)arg;
    byn_str args[2] = {S("-c"), S("trap '' INT; sleep 1")};
    byn_process out = {0};
    byn_io_run_with(S("/bin/sh"), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, 60000, &out, NULL, &byn_general);
    freed(&out);
    return NULL;
}

static void interrupted(const char* list) {
    pid_t p = fork();
    if (p == 0) {
        execl(self, self, "endless", list, (char*)NULL);
        _exit(127);
    }
    int status = 0;
    while (waitpid(p, &status, 0) < 0) {}
    struct timespec settle = {0, 300000000};
    nanosleep(&settle, NULL);
    int started = 0, alive = 0, id;
    FILE* f = fopen(list, "r");
    while (f && fscanf(f, "%d", &id) == 1) {
        started++;
        if (kill(id, 0) == 0) {
            alive++;
            kill(id, SIGKILL);
        }
    }
    if (f) fclose(f);
    printf("interrupt: signal %d started %s alive %d\n", WIFSIGNALED(status) ? WTERMSIG(status) : 0, started >= 3 ? "yes" : "no", alive);
}

static void without_streams(void) {
    fflush(stdout);
    pid_t p = fork();
    if (p == 0) {
        execl("/bin/sh", "sh", "-c", "exec \"$0\" bare 0<&- 1>&-", self, (char*)NULL);
        _exit(127);
    }
    int status = 0;
    while (waitpid(p, &status, 0) < 0) {}
    printf("no streams: exit %d\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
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
    if (argc == 2 && strcmp(argv[1], "bare") == 0) {
        byn_str args[2] = {S("-c"), S("echo hi; echo err >&2")};
        byn_process out = {0};
        if (byn_io_run_with(S("/bin/sh"), args, 2, NULL, NULL, -1, NULL, NULL, NULL, 0, -1, &out, NULL, &byn_general) != 0) return 1;
        bool right = out.out.len == 3 && out.err.len == 4;
        freed(&out);
        return right ? 0 : 3;
    }
    if (argc == 3 && strcmp(argv[1], "endless") == 0) {
        pthread_t id;
        pthread_create(&id, NULL, stubborn_run, NULL);
        for (int i = 0; i < 3; i++) pthread_create(&id, NULL, endless_run, argv[2]);
        struct timespec some = {0, 500000000};
        nanosleep(&some, NULL);
        kill(getpid(), SIGINT);
        for (;;) nanosleep(&some, NULL);
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    self = argv[0];
    snprintf(baseline, sizeof baseline, "%d", inheritable());
    pthread_t ids[THREADS], files;
    big = calloc(1, 1 << 20);
    if (!big) return 2;
    char path[64], list[64];
    snprintf(path, sizeof path, "/tmp/byn-run-threads-%d", (int)getpid());
    snprintf(list, sizeof list, "/tmp/byn-run-threads-%d.ids", (int)getpid());

    reading = true;
    if (pthread_create(&files, NULL, files_run, path) != 0) return 2;
    start(ids, fds_run);
    join(ids);
    __atomic_store_n(&reading, false, __ATOMIC_SEQ_CST);
    pthread_join(files, NULL);
    unlink(path);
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

    start(ids, feed_run);
    join(ids);
    printf("input: failed %d\n", total(failed));

    if (pthread_create(&ids[0], NULL, masked_run, NULL) != 0) return 2;
    pthread_join(ids[0], NULL);
    printf("blocked: survived %d\n", total(leaked));
    without_streams();
    interrupted(list);
    unlink(list);
    return 0;
}

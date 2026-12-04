/* The Windows completion-port loop (spec 027 T28; run.sh skips it elsewhere): (a) a wake posted from another thread
 * ends a port wait that only the fake clock's advance can satisfy, and stale wakes posted before the run end no wait
 * early; (b) sleepers wake in deadline order through the port wait, on a clock shifted far from
 * byn_io_monotonic_nanos; (c) a fiber parked on `cmd.exe /d /c exit 3` gets exit code 3; (d) a fiber parked on an
 * overlapped named pipe wakes readable after another fiber writes and with end of stream after it closes; (e) a
 * cancel wakes fibers parked on a never-exiting child, on a child that exited after its callback posted, and on a
 * pipe, each with the cancel status, leaving no packet in the port; both children are then still waitable; (f) the
 * stack cache is within its cap; (g) a negative and a closed descriptor return BYN_WAIT_ERR instead of the CRT
 * invalid-parameter abort. Prints the traces, then "ok", else one line per failed check. A watchdog thread
 * ends a hung wait after 20 s. */
#include "bayan-rt.h"
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define MS 1000000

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

static DWORD WINAPI watchdog(void* p) {
    (void)p;
    Sleep(20000);
    printf("timeout\n");
    fflush(stdout);
    ExitProcess(2);
}

static BOOL spawn(const wchar_t* line, DWORD flags, PROCESS_INFORMATION* pi) {
    wchar_t buf[128];
    wcscpy(buf, line);
    STARTUPINFOW si;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    return CreateProcessW(NULL, buf, NULL, NULL, FALSE, flags, NULL, NULL, &si, pi);
}

/* An overlapped inbound pipe server end as a C descriptor, and a synchronous client end for writing. */
static int open_pipe(int n, HANDLE* server, HANDLE* client) {
    wchar_t name[96];
    swprintf(name, 96, L"\\\\.\\pipe\\bayan-fiber-iocp-%lu-%d", (unsigned long)GetCurrentProcessId(), n);
    *server = CreateNamedPipeW(name, PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 4096,
                               4096, 0, NULL);
    if (*server == INVALID_HANDLE_VALUE) return -1;
    *client = CreateFileW(name, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (*client == INVALID_HANDLE_VALUE) return -1;
    return _open_osfhandle((intptr_t)*server, _O_RDONLY);
}

/* ── (a) wake from another thread ── */

static volatile LONG64 fake;

static int64_t fake_clock(void) {
    return InterlockedCompareExchange64(&fake, 0, 0);
}

static DWORD WINAPI advance_and_wake(void* p) {
    (void)p;
    Sleep(50);
    InterlockedExchange64(&fake, (LONG64)1000000 * MS);
    byn_sched_wake();
    return 0;
}

static void long_sleeper(void* p) {
    (void)p;
    byn_sched_sleep((int64_t)1000000 * MS); /* 1000 s on the fake clock */
    note("woke");
}

static int64_t real_start;

static void short_sleeper(void* p) {
    (void)p;
    byn_sched_sleep(20 * MS);
    note(byn_io_monotonic_nanos() - real_start >= 20 * MS ? "slept" : "early");
}

/* ── (b) deadline order ── */

static int64_t shifted_clock(void) {
    return byn_io_monotonic_nanos() + (int64_t)1000000000 * 1000000; /* 10^15 ns ahead */
}

static void sleeper(void* p) {
    const char* name = p;
    int64_t ms = name[0] == 'e' ? 15 : (name[1] - '0') * 10;
    int64_t wake = shifted_clock() + ms * MS;
    byn_sched_sleep(ms * MS);
    note(shifted_clock() >= wake ? name : "early");
}

/* ── (c) child exit ── */

static int exit_pid;

static void child_waiter(void* p) {
    (void)p;
    int status = -2;
    uint32_t st = byn_sched_wait_child(exit_pid, &status);
    char at[32];
    snprintf(at, sizeof at, "%u:%d", st, status);
    note(at);
}

/* ── (d) pipe readiness ── */

static int pfd;
static HANDLE pserver, pclient;

static void pipe_reader(void* p) {
    (void)p;
    int ready;
    note("r-park");
    byn_sched_wait_fd(pfd, BYN_WAIT_READ, &ready);
    char at[32];
    snprintf(at, sizeof at, "r-ready:%d", ready);
    note(at);
    /* the real read: an event with its low bit set keeps its completion out of the port */
    char b = 0;
    DWORD got = 0;
    OVERLAPPED ov;
    memset(&ov, 0, sizeof ov);
    HANDLE ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    ov.hEvent = (HANDLE)((uintptr_t)ev | 1);
    if (!ReadFile(pserver, &b, 1, NULL, &ov) && GetLastError() != ERROR_IO_PENDING) fail("pipe read failed");
    if (!GetOverlappedResult(pserver, &ov, &got, TRUE)) fail("pipe read result failed");
    CloseHandle(ev);
    snprintf(at, sizeof at, "r-got:%c:%lu", b, (unsigned long)got);
    note(at);
    byn_sched_wait_fd(pfd, BYN_WAIT_READ, &ready);
    snprintf(at, sizeof at, "r-eof:%d", ready);
    note(at);
}

static void pipe_writer(void* p) {
    (void)p;
    byn_sched_sleep(10 * MS);
    DWORD put;
    note("w-write");
    WriteFile(pclient, "x", 1, &put, NULL);
    byn_sched_sleep(10 * MS);
    note("w-close");
    CloseHandle(pclient);
}

/* ── (e) cancel ── */

static PROCESS_INFORMATION never, late;
static int cfd;
static HANDLE cserver, cclient;
static uint32_t never_st = 1, late_st = 1, pipe_st = 1;
static int pipe_ready = -1;

static uint32_t wait_never(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int status;
    return never_st = byn_sched_wait_child((int)never.dwProcessId, &status);
}

static uint32_t wait_late(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    int status;
    return late_st = byn_sched_wait_child((int)late.dwProcessId, &status);
}

static uint32_t wait_pipe(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    return pipe_st = byn_sched_wait_fd(cfd, BYN_WAIT_READ, &pipe_ready);
}

/* Runs after the three have parked: lets `late` exit and its callback post, without returning to the scheduler, so
 * its packet is still in the port when the failure cancels the scope. */
static uint32_t release_then_fail(void* arg, void** payload) {
    (void)arg;
    (void)payload;
    ResumeThread(late.hThread);
    WaitForSingleObject(late.hProcess, INFINITE);
    Sleep(100);
    return 7;
}

static uint32_t scope_exit;

static void cancel_main(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, wait_never, NULL);
    byn_scope_spawn(&s, wait_late, NULL);
    byn_scope_spawn(&s, wait_pipe, NULL);
    byn_scope_spawn(&s, release_then_fail, NULL);
    scope_exit = byn_scope_exit(&s, false);
}

static int later_never = -2, later_late = -2;

static void wait_both(void* p) {
    (void)p;
    byn_sched_wait_child((int)late.dwProcessId, &later_late);
    byn_sched_wait_child((int)never.dwProcessId, &later_never);
}

/* ── (g) a negative and a closed descriptor ── */

static int neg_result, closed_result;
static int closed_fd;

static void neg_reader(void* p) {
    (void)p;
    uint32_t st = byn_sched_wait_fd(-1, BYN_WAIT_READ, &neg_result);
    note(st == 0 && (neg_result & BYN_WAIT_ERR) ? "neg-err" : "neg-bad");
}

static void closed_reader(void* p) {
    (void)p;
    uint32_t st = byn_sched_wait_fd(closed_fd, BYN_WAIT_READ, &closed_result);
    note(st == 0 && (closed_result & BYN_WAIT_ERR) ? "closed-err" : "closed-bad");
}

static void bad_fds(void) {
    HANDLE server, client;
    closed_fd = open_pipe(3, &server, &client);
    if (closed_fd < 0) {
        fail("pipe failed");
        return;
    }
    CloseHandle(client);
    _close(closed_fd); /* a descriptor in range but closed: _get_osfhandle returns INVALID_HANDLE_VALUE */
    byn_sched_spawn(neg_reader, NULL);
    byn_sched_spawn(closed_reader, NULL);
    byn_sched_run();
}

/* ── (f) stack cache ── */

static void yield_once(void* p) {
    (void)p;
    byn_sched_yield();
}

int main(void) {
    CreateThread(NULL, 0, watchdog, NULL, 0, NULL);

    byn_sched_wake();
    byn_sched_wake();
    real_start = byn_io_monotonic_nanos();
    byn_sched_spawn(short_sleeper, NULL);
    byn_sched_run();
    byn_sched_set_clock(fake_clock, NULL);
    byn_sched_spawn(long_sleeper, NULL);
    HANDLE t = CreateThread(NULL, 0, advance_and_wake, NULL, 0, NULL);
    byn_sched_run();
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    flush("wake");

    byn_sched_set_clock(shifted_clock, NULL);
    static const char* names[] = {"s30", "s10", "s20", "e1", "e2"};
    for (int i = 0; i < 5; i++) byn_sched_spawn(sleeper, (void*)names[i]);
    byn_sched_run();
    byn_sched_set_clock(NULL, NULL);
    flush("timers");

    PROCESS_INFORMATION pi;
    if (!spawn(L"cmd.exe /d /c exit 3", 0, &pi)) fail("spawn failed");
    exit_pid = (int)pi.dwProcessId;
    byn_sched_child_register(exit_pid);
    byn_sched_spawn(child_waiter, NULL);
    byn_sched_run();
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    flush("child");

    pfd = open_pipe(1, &pserver, &pclient);
    if (pfd < 0) fail("pipe failed");
    byn_sched_spawn(pipe_reader, NULL);
    byn_sched_spawn(pipe_writer, NULL);
    byn_sched_run();
    _close(pfd);
    flush("pipe");

    bad_fds();
    flush("bad-fds");

    if (!spawn(L"cmd.exe /d /c exit 5", CREATE_SUSPENDED, &never) || !spawn(L"cmd.exe /d /c exit 3", CREATE_SUSPENDED, &late))
        fail("spawn failed");
    byn_sched_child_register((int)never.dwProcessId);
    byn_sched_child_register((int)late.dwProcessId);
    cfd = open_pipe(2, &cserver, &cclient);
    if (cfd < 0) fail("pipe failed");
    byn_sched_spawn(cancel_main, NULL);
    byn_sched_run();
    int left = byn_sched_port_drain();
    printf("cancel never %d, late %d, pipe %d:%d, exit %u, packets left %d\n", never_st == BYN_STATUS_CANCELED,
           late_st == BYN_STATUS_CANCELED, pipe_st == BYN_STATUS_CANCELED, pipe_ready, scope_exit, left);
    TerminateProcess(never.hProcess, 5);
    byn_sched_spawn(wait_both, NULL);
    byn_sched_run();
    printf("after cancel late %d, never %d\n", later_late, later_never);
    CloseHandle(cclient);
    _close(cfd);
    CloseHandle(never.hThread);
    CloseHandle(never.hProcess);
    CloseHandle(late.hThread);
    CloseHandle(late.hProcess);

    for (int i = 0; i < 20; i++) byn_sched_spawn(yield_once, NULL);
    byn_sched_run();
    printf("cache within cap %d\n", byn_fiber_cache_count() <= BYN_FIBER_CACHE_MAX);
    if (!failed) printf("ok\n");
    return failed;
}

/* The Windows stdin reader thread (spec 027 T105, R11; run.sh skips it elsewhere). Stdin is an anonymous pipe, whose
 * handle is synchronous, so the completion port cannot wait on it and the reader thread must.
 * (a) Scheduled: a line reader parks while the thread reads, so a writer fiber runs meanwhile; stdout's buffered prompt
 *     is in its pipe before the first read parks; a chunk reader C and D wait their turn in FIFO order; a waiter whose
 *     scope is canceled leaves the queue; the chunk reads take the line read's read-ahead first.
 * (b) A fiber canceled while the thread's read is in flight: CancelSynchronousIo aborts ReadFile so no stdin is
 *     consumed (bytes written after the cancel stay in the pipe until a later read restarts the thread).
 * (c) Blocking (no fiber) right after a canceled read: a line read and read(to:) go through the thread in order.
 * (d) readAllBytes goes through the thread to the end of stdin; then two line readers and a chunk reader all see the
 *     end (0 bytes ends stdin for every later read).
 * (e) A child of this driver whose reader thread is still alive exits when main returns (never joined at exit).
 * (f) A fiber parks on a stdin line read while another fiber spawns a child that inherits stdin through Io.run
 *     (calling GetFileType on STD_INPUT_HANDLE); the child exits within 5 s and a line written after completes the read.
 * Prints one line per part, then "ok", else one line per failed check. A watchdog thread ends a hung wait after 20 s. */
#include "bayan-rt.h"
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#define TOO_LONG 99

static int failed;
static char trace[1024];
static size_t tlen;
static HANDLE in_w, out_r;
static char res_l[256], res_c[64], res_d[64], res_q[64], prompt[32];
static bool wrote;
static bool wrote_before_l;

static void fail(const char* what) {
    fprintf(stderr, "%s\n", what);
    failed = 1;
}

static void note(const char* s) {
    tlen += (size_t)snprintf(trace + tlen, sizeof trace - tlen, " %s", s);
}

static DWORD WINAPI watchdog(void* p) {
    (void)p;
    Sleep(20000);
    fprintf(stderr, "timeout\n");
    ExitProcess(2);
}

static void put(const char* data) {
    DWORD put = 0;
    if (!WriteFile(in_w, data, (DWORD)strlen(data), &put, NULL) || put != strlen(data)) fail("write to stdin failed");
}

static void line_text(char* at, size_t cap, const char* who, uint32_t st, byn_str s, bool got) {
    if (st == BYN_STATUS_CANCELED) snprintf(at, cap, "%s:canceled", who);
    else if (st) snprintf(at, cap, "%s:err%u", who, st);
    else if (!got) snprintf(at, cap, "%s:null", who);
    else snprintf(at, cap, "%s:[%.*s]", who, (int)s.len, (const char*)s.ptr);
    if (!st && got) byn_release(&byn_general, (void*)s.ptr);
}

static void chunk_text(char* at, size_t cap, const char* who, uint32_t st, uint8_t* buf, int64_t got) {
    for (int64_t i = 0; i < got; i++) buf[i] = buf[i] == '\n' ? '/' : buf[i];
    snprintf(at, cap, "%s:%u:[%.*s]", who, st, (int)got, (const char*)buf);
}

/* ── (a) ── */

static void line_reader(void* p) {
    (void)p;
    size_t len = 0;
    for (int i = 0; i < 3; i++) {
        byn_str s;
        bool got;
        uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
        if (i == 0) wrote_before_l = wrote;
        char at[64];
        line_text(at, sizeof at, "L", st, s, got);
        len += (size_t)snprintf(res_l + len, sizeof res_l - len, "%s%s", i ? " " : "", at);
        if (st || !got) break;
    }
}

static void chunk_reader(void* p) {
    char* res = p;
    uint8_t buf[4];
    int64_t got = -1;
    uint32_t st = byn_io_stdin_read(buf, sizeof buf, &got);
    chunk_text(res, 64, res == res_c ? "C" : "D", st, buf, got);
    note(res == res_c ? "C" : "D"); /* the order they were served in */
}

static uint32_t queued_reader(void* p, void** payload) {
    (void)p, (void)payload;
    uint8_t buf[4];
    int64_t got;
    uint32_t st = byn_io_stdin_read(buf, sizeof buf, &got);
    snprintf(res_q, sizeof res_q, "%s", st == BYN_STATUS_CANCELED ? "Q:canceled" : "Q:read");
    return st;
}

static void canceler(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, queued_reader, NULL);
    byn_sched_yield();
    byn_scope_cancel(&s);
    byn_scope_exit(&s, false);
}

static void writer(void* p) {
    (void)p;
    DWORD avail = 0, got = 0;
    if (PeekNamedPipe(out_r, NULL, 0, NULL, &avail, NULL) && avail > 0) {
        if (avail > sizeof prompt - 1) avail = sizeof prompt - 1;
        if (!ReadFile(out_r, prompt, avail, &got, NULL)) got = 0;
    }
    prompt[got] = 0;
    wrote = true;
    put("one\ntwo\nthree\nfour\n");
}

/* ── (b) ── */

static char res_x[64], res_y[64];

static uint32_t cancel_reader(void* p, void** payload) {
    (void)payload;
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    if (p) line_text((char*)p, 64, "X", st, s, got);
    else if (!st && got) byn_release(&byn_general, (void*)s.ptr);
    return st;
}

static void cancel_owner(void* p) {
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, cancel_reader, p);
    byn_sched_sleep(20000000); /* X asks the thread and parks; the thread is in ReadFile when the cancel comes */
    byn_scope_cancel(&s);
    byn_scope_exit(&s, false);
}

static void late_reader(void* p) {
    (void)p;
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    line_text(res_y, sizeof res_y, "Y", st, s, got);
}

/* ── (c), (d) ── */

static DWORD WINAPI delayed_write(void* p) {
    Sleep(30);
    put((const char*)p);
    return 0;
}

static DWORD WINAPI delayed_close(void* p) {
    Sleep(30);
    put((const char*)p);
    CloseHandle(in_w);
    in_w = NULL;
    return 0;
}

static char res_e1[32], res_e2[32], res_e3[32];

static void end_line(void* p) {
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    line_text(p, 32, p == res_e1 ? "E1" : "E2", st, s, got);
}

static void end_chunk(void* p) {
    (void)p;
    uint8_t buf[4];
    int64_t got = -1;
    uint32_t st = byn_io_stdin_read(buf, sizeof buf, &got);
    chunk_text(res_e3, sizeof res_e3, "E3", st, buf, got);
}

/* ── (e) ── */

static uint32_t exit_reader(void* p, void** payload) {
    (void)p, (void)payload;
    byn_str s;
    bool got;
    return byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
}

static void exit_owner(void* p) {
    (void)p;
    byn_scope s;
    byn_scope_open(&s, 0);
    byn_scope_spawn(&s, exit_reader, NULL);
    byn_sched_sleep(20000000);
    byn_scope_cancel(&s);
    byn_scope_exit(&s, false);
}

/* The child: a read parks on the thread, its scope is canceled, and main returns while the thread is in ReadFile. */
static int child_main(void) {
    byn_sched_spawn(exit_owner, NULL);
    byn_sched_run();
    return 7;
}

static const char* child_exit(void) {
    HANDLE r, w;
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    if (!CreatePipe(&r, &w, &sa, 0)) return "pipe-failed";
    SetHandleInformation(w, HANDLE_FLAG_INHERIT, 0);
    wchar_t self[MAX_PATH], line[MAX_PATH + 16];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    swprintf(line, MAX_PATH + 16, L"\"%ls\" exit", self);
    STARTUPINFOW si;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = r;
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, line, NULL, NULL, TRUE, 0, NULL, NULL, &si, &pi)) return "spawn-failed";
    CloseHandle(r);
    DWORD wr = WaitForSingleObject(pi.hProcess, 5000);
    DWORD code = 0;
    GetExitCodeProcess(pi.hProcess, &code);
    if (wr != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 9);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(w); /* kept open until now: the child's read never ends on its own */
    if (wr != WAIT_OBJECT_0) return "hung";
    return code == 7 ? "exited" : "bad-code";
}

/* ── (f) ── */

static char res_f_child[64], res_f_line[64];

static void inherit_reader(void* p) {
    (void)p;
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    line_text(res_f_line, sizeof res_f_line, "F", st, s, got);
}

static void inherit_spawner(void* p) {
    (void)p;
    byn_sched_sleep(20000000); /* let inherit_reader's thread enter ReadFile */
    byn_str self = {0};
    if (!byn_rt_executable_path(&self, &byn_general)) {
        snprintf(res_f_child, sizeof res_f_child, "f:no-exe");
        put("after\n");
        return;
    }
    byn_str arg = BYN_STR("inherit", 7);
    byn_process proc = {0};
    int64_t t0 = byn_io_monotonic_nanos();
    uint32_t st = byn_io_run(self, &arg, 1, &proc, NULL, &byn_general);
    int64_t dt_ms = (byn_io_monotonic_nanos() - t0) / 1000000;
    byn_release(&byn_general, (void*)self.ptr);
    byn_release(&byn_general, (void*)proc.out.ptr);
    byn_release(&byn_general, (void*)proc.err.ptr);
    if (st == 0 && proc.exit_code == 0 && dt_ms <= 5000)
        snprintf(res_f_child, sizeof res_f_child, "f:child exited");
    else if (st == 0 && proc.exit_code == 0)
        snprintf(res_f_child, sizeof res_f_child, "f:child slow:%lldms", (long long)dt_ms);
    else
        snprintf(res_f_child, sizeof res_f_child, "f:child err:%u code:%d", st, proc.exit_code);
    put("after\n");
}

int main(int argc, char** argv) {
    if (argc > 1 && strcmp(argv[1], "exit") == 0) return child_main();
    if (argc > 1 && strcmp(argv[1], "inherit") == 0) {
        (void)GetFileType(GetStdHandle(STD_INPUT_HANDLE));
        return 0;
    }
    CreateThread(NULL, 0, watchdog, NULL, 0, NULL);

    HANDLE in_r, out_w;
    if (!CreatePipe(&in_r, &in_w, NULL, 0) || !CreatePipe(&out_r, &out_w, NULL, 0)) return 2;
    int saved = _dup(1);
    int fi = _open_osfhandle((intptr_t)in_r, _O_RDONLY | _O_BINARY);
    int fo = _open_osfhandle((intptr_t)out_w, _O_WRONLY | _O_BINARY);
    if (fi < 0 || fo < 0 || _dup2(fi, 0) != 0 || _dup2(fo, 1) != 0) return 2;
    _close(fi);
    _close(fo);

    /* ── (a) ── */
    byn_io_write(1, (byn_str){(const uint8_t*)"prompt", 6});
    byn_sched_spawn(line_reader, NULL);
    byn_sched_spawn(chunk_reader, res_c);
    byn_sched_spawn(chunk_reader, res_d);
    byn_sched_spawn(canceler, NULL);
    byn_sched_spawn(writer, NULL);
    byn_sched_run();
    char line_a[512];
    snprintf(line_a, sizeof line_a, "sched %s %s %s %s order%s prompt:[%s] parked:%d", res_l, res_c, res_d, res_q, trace,
             prompt, wrote_before_l);
    tlen = 0;
    trace[0] = 0;

    /* ── (b) ── */
    byn_sched_spawn(cancel_owner, res_x);
    byn_sched_run();
    Sleep(30); /* let CancelSynchronousIo finish returning the thread to IDLE */
    put("late\n");
    Sleep(30); /* an un-canceled ReadFile would consume "late\n" here */
    DWORD unconsumed = 0;
    PeekNamedPipe((HANDLE)_get_osfhandle(0), NULL, 0, NULL, &unconsumed, NULL);
    byn_sched_spawn(late_reader, NULL);
    byn_sched_run();

    /* ── (f) ── (runs before (d) closes stdin) */
    byn_sched_spawn(inherit_reader, NULL);
    byn_sched_spawn(inherit_spawner, NULL);
    byn_sched_run();

    /* ── (c) ── */
    byn_sched_spawn(cancel_owner, NULL); /* right before the blocking read, so it must share the thread path */
    byn_sched_run();
    HANDLE t = CreateThread(NULL, 0, delayed_write, "blk\nrest", 0, NULL);
    byn_str s;
    bool got;
    uint32_t st = byn_io_stdin_read_line(16, &s, &got, TOO_LONG, &byn_general);
    char blk[64];
    line_text(blk, sizeof blk, "b1", st, s, got);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    uint8_t one[1];
    int64_t n = 0;
    st = byn_io_read_stdin_some(one, 1, &n);
    char some[48];
    snprintf(some, sizeof some, "some:%u:[%.*s]", st, (int)n, (const char*)one);

    /* ── (d) ── */
    t = CreateThread(NULL, 0, delayed_close, "tail", 0, NULL);
    uint8_t* all = NULL;
    int64_t len = 0;
    st = byn_io_read_stdin_bytes(&all, &len, &byn_general);
    char alls[64];
    snprintf(alls, sizeof alls, "all:%u:[%.*s]", st, (int)len, (const char*)all);
    byn_release(&byn_general, all);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    byn_sched_spawn(end_line, res_e1);
    byn_sched_spawn(end_line, res_e2);
    byn_sched_spawn(end_chunk, NULL);
    byn_sched_run();

    /* ── (e) ── */
    const char* ex = child_exit();

    _dup2(saved, 1);
    _close(saved);
    printf("%s\n", line_a);
    printf("cancel %s unconsumed:%lu %s\n", res_x, (unsigned long)unconsumed, res_y);
    printf("blocking %s %s %s\n", blk, some, alls);
    printf("end %s %s %s\n", res_e1, res_e2, res_e3);
    printf("exit %s\n", ex);
    printf("%s %s\n", res_f_child, res_f_line);
    if (!failed) printf("ok\n");
    return failed;
}

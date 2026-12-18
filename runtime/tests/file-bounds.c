/* `File` bounds (docs/design/2026-12-17-std-file-handle.md): byn_file_write refuses a write whose end would pass
 * INT64_MAX and writes nothing; byn_file_read_at refuses a negative offset (the emitter traps one first) and reads
 * nothing; the nanosecond times of byn_fs_modified and byn_file_identity_of saturate at the int64 range, from POSIX
 * seconds and nanoseconds and from a Windows FILETIME. The handle's write offset and the time helpers are private to
 * the runtime, so this driver includes bayan-rt.c and is built alone. Run in a scratch directory. Prints "ok", else
 * one line per failed check. BYN_RT_WIN_TEST builds the Windows FILETIME helper on every system. */
#define BYN_RT_WIN_TEST
#include "bayan-rt.c"
#include <stdio.h>

static int failed;

static void check(int ok, const char* what) {
    if (!ok) {
        printf("%s\n", what);
        failed = 1;
    }
}

int main(void) {
#ifndef _WIN32 /* byn_ns_from_parts is the POSIX helper, not built on Windows */
    check(byn_ns_from_parts(0, 5) == 5, "parts 0.5");
    check(byn_ns_from_parts(-1, 999999999) == -1, "parts -1 + 999999999");
    check(byn_ns_from_parts(9223372036, 854775807) == INT64_MAX, "parts at INT64_MAX");
    check(byn_ns_from_parts(9223372036, 854775808) == INT64_MAX, "parts one past INT64_MAX");
    check(byn_ns_from_parts(INT64_MAX, 0) == INT64_MAX, "parts INT64_MAX seconds");
    check(byn_ns_from_parts(-9223372036, -854775808) == INT64_MIN, "parts at INT64_MIN");
    check(byn_ns_from_parts(-9223372037, 0) == INT64_MIN, "parts one second before INT64_MIN");
    check(byn_ns_from_parts(INT64_MIN, 0) == INT64_MIN, "parts INT64_MIN seconds");
#endif
    check(byn_ns_from_filetime(116444736000000000u) == 0, "filetime 1970");
    check(byn_ns_from_filetime(116444736000000001u) == 100, "filetime 1970 + 100 ns");
    check(byn_ns_from_filetime(UINT64_MAX) == INT64_MAX, "filetime UINT64_MAX");
    check(byn_ns_from_filetime((uint64_t)INT64_MAX) == INT64_MAX, "filetime INT64_MAX");
    check(byn_ns_from_filetime(0) == INT64_MIN, "filetime 1601");

    const char* name = "file-bounds.tmp";
    byn_str path = {(const uint8_t*)name, (int64_t)strlen(name)};
    byn_file* f = NULL;
    check(byn_file_open(path, true, &f) == 0 && f, "create");
    if (!f) return 1;
    check(byn_file_write(f, (const uint8_t*)"abc", 3) == 0 && f->at == 3, "write abc");
    f->at = INT64_MAX - 1;
    check(byn_file_write(f, (const uint8_t*)"de", 2) == BYN_IO_INVALID_INPUT, "write past INT64_MAX refused");
    check(f->at == INT64_MAX - 1, "refused write keeps the offset");
    f->at = 3;
    check(byn_file_write(f, (const uint8_t*)"d", 1) == 0 && f->at == 4, "write d");
    int64_t size = -1;
    check(byn_file_size(f, &size) == 0 && size == 4, "size 4");
    uint8_t buf[8];
    int64_t got = -1;
    check(byn_file_read_at(f, -1, buf, 4, &got) == BYN_IO_INVALID_INPUT && got == 0, "negative offset refused");
    check(byn_file_read_at(f, INT64_MIN, buf, 4, &got) == BYN_IO_INVALID_INPUT && got == 0, "INT64_MIN offset refused");
    check(byn_file_read_at(f, 0, buf, 8, &got) == 0 && got == 4 && memcmp(buf, "abcd", 4) == 0, "read abcd");
    check(byn_file_read_at(f, 4, buf, 8, &got) == 0 && got == 0, "read at the end");
    byn_file_identity id;
    check(byn_file_identity_of(f, &id) == 0 && id.size == 4 && id.modified > 0, "identity");
    byn_file_drop(f);
    remove(name);
    if (!failed) printf("ok\n");
    return failed;
}

/* BYN_RUNTIME_VERSION against the built-in error codes it was given with (spec §8: the version is bumped by every change
 * that moves a built-in code). `Utf8Error.invalidSequence` follows the last `IoError` case, so its code names the table.
 * Each row is a version and that code as it was on `dev`; the current version must have a row, and its code must be
 * today's. A change that moves the codes without a bump fails here; it adds a row for the new version.
 * Prints "ok", else one line per failed check. */
#include "bayan-rt.h"
#include <stdio.h>

static const struct {
    int version;
    unsigned utf8;
} rows[] = {
    {12, 14u}, /* dec, property and fuzz tests: `IoError` 1-13 */
    {13, 15u}, /* `IoError.alreadyExists` 14 (spec 015 T15, Q1140) */
    {14, 15u}, /* spec 031 `Os`/`Arch` ordinals for BYN_HOST_OS/ARCH; error codes unchanged */
    {15, 15u}, /* float F3: the float text engine routed (revision 0030); error codes unchanged */
    {16, 15u}, /* `File` (Io.open, Io.create); error codes unchanged */
    {17, 15u}, /* `File` bounds: write and read offsets, saturated times, fstat on EINTR; error codes unchanged */
    {18, 15u}, /* `Utf8Invalid` typedef (a shown `invalid:` argument in an assert); error codes unchanged */
    {19, 15u}, /* `Fs.entries` (byn_fs_entries, byn_fs_entry); error codes unchanged */
    {24, 15u}, /* `File` offsets past a 32-bit off_t refused, Windows size and FILETIME clamps; error codes unchanged */
    {27, 15u}, /* byn_ns_from_parts only off Windows, byn_ns_from_filetime only on it (no unused-function warnings); error codes unchanged */
    {28, 15u}, /* `byn_sort_ctx` (`List.sort(by:)`); `byn_sort` sorts through it; error codes unchanged */
    {30, 15u}, /* `Test.skip`: `byn_test_skip`, `byn_test_skip_report`; error codes unchanged */
    {31, 15u}, /* callback registry grows in chunks past 4096 slots; misuse panics before the closed short-circuit; error codes unchanged */
    {32, 15u}, /* `Fs.entries`: fstatat on the open folder, Windows drive-relative and long paths, reparse tags, saturated sizes; byn_ns_from_filetime built for tests (BYN_RT_WIN_TEST); error codes unchanged */
    {33, 15u}, /* Io.Hosted: BYN_IO_HOSTED, byn_io_hosted_prepare, byn_io_turn, the helper thread; error codes unchanged */
    {34, 15u}, /* Process.cleanup: byn_process_cleanup_set, byn_process_cleanup_run; Signals; error codes unchanged */
    {35, 15u}, /* `BYN_WRITE_OWN`, `byn_strbuf_own`, `byn_strbuf_view`; `byn_strbuf_release` frees only TEMP and OWN writers (spec 036 R1); error codes unchanged */
    {36, 15u}, /* Q1400: `byn_str_release` frees the fresh text block a caller owns; error codes unchanged */
    {37, 15u}, /* Q1413: `byn_rel`, `byn_rel_defer`, `byn_rel_drain`; signal masks set per thread; error codes unchanged */
    {38, 15u}, /* Q1420: `byn_task_keep`, `byn_task.joined`; error codes unchanged */
    {39, 15u}, /* `Fs.rename(replacing:)`: byn_fs_rename_to; `Io.create(replacing:)`, `Fs.syncDirectory`, `Fs.readLink`, `Fs.symlink`, `Fs.info` (byn_fs_info), extended attributes (byn_fs_xattr_*), `Fs.clone`; error codes unchanged */
    {40, 15u}, /* `byn_channel_try_room`, `byn_channel_try_send` under the channel's lock, `byn_task.drop`; error codes unchanged */
    {41, 15u}, /* thread-per-fiber backend under BYN_FIBER_THREAD (Plan 030); error codes unchanged */
    {42, 15u}, /* `byn_panic_catch` (`Test.assertPanics`), `byn_file_append` (Q1390), same-file `Fs.rename` (Q1423); error codes unchanged */
    {43, 15u}, /* spec 033 `Text`: `byn_text`, `byn_text_copy`, `byn_text_str`, `byn_text_release`; error codes unchanged */
    {44, 15u}, /* Q1380: `StrBuf.toText` (`byn_strbuf_to_text`); error codes unchanged */
};

int main(void) {
    int found = 0, failed = 0;
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; i++) {
        if (rows[i].version != BYN_RUNTIME_VERSION) continue;
        found = 1;
        if (rows[i].utf8 != BYN_UTF8_INVALID_SEQUENCE) {
            printf("version %d was given with Utf8Error %u; the runtime has Utf8Error %u\n", BYN_RUNTIME_VERSION,
                   rows[i].utf8, BYN_UTF8_INVALID_SEQUENCE);
            failed = 1;
        }
    }
    if (!found) {
        printf("version %d has no row\n", BYN_RUNTIME_VERSION);
        failed = 1;
    }
    if (!failed) printf("ok\n");
    return 0;
}

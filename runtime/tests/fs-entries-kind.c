/* `Fs.entries` record parts (docs/design/2026-12-17-std-dir-entries.md): a Windows entry's kind from its attributes
 * and reparse tag (only a symbolic link or a junction is `.symlink`; an AF_UNIX socket or a WSL fifo or device is
 * `.other`; another reparse point is its file or folder), and a byte count past INT64_MAX saturating. Both helpers are
 * private to the runtime, so this driver includes bayan-rt.c (with BYN_FS_WIN_KIND_TEST, which builds the Windows
 * classification on every system) and is built alone. Prints "ok", else one line per failed check. */
#define BYN_FS_WIN_KIND_TEST
#include "bayan-rt.c"
#include <stdio.h>

static int failed;

static void check(int ok, const char* what) {
    if (!ok) {
        printf("%s\n", what);
        failed = 1;
    }
}

enum { DIR_ = 0x10u, DEVICE = 0x40u, NORMAL = 0x80u, REPARSE = 0x400u };

int main(void) {
    check(byn_fs_win_entry_kind(NORMAL, 0) == BYN_FS_ENTRY_FILE, "plain file");
    check(byn_fs_win_entry_kind(DIR_, 0) == BYN_FS_ENTRY_DIRECTORY, "plain folder");
    check(byn_fs_win_entry_kind(DEVICE, 0) == BYN_FS_ENTRY_OTHER, "device");
    check(byn_fs_win_entry_kind(REPARSE, 0xA000000Cu) == BYN_FS_ENTRY_SYMLINK, "file symlink");
    check(byn_fs_win_entry_kind(REPARSE | DIR_, 0xA000000Cu) == BYN_FS_ENTRY_SYMLINK, "folder symlink");
    check(byn_fs_win_entry_kind(REPARSE | DIR_, 0xA0000003u) == BYN_FS_ENTRY_SYMLINK, "junction");
    check(byn_fs_win_entry_kind(REPARSE, 0x80000023u) == BYN_FS_ENTRY_OTHER, "AF_UNIX socket");
    check(byn_fs_win_entry_kind(REPARSE, 0x80000024u) == BYN_FS_ENTRY_OTHER, "WSL fifo");
    check(byn_fs_win_entry_kind(REPARSE, 0x80000025u) == BYN_FS_ENTRY_OTHER, "WSL character device");
    check(byn_fs_win_entry_kind(REPARSE, 0x80000026u) == BYN_FS_ENTRY_OTHER, "WSL block device");
    check(byn_fs_win_entry_kind(REPARSE, 0x9000001Au) == BYN_FS_ENTRY_FILE, "cloud placeholder file");
    check(byn_fs_win_entry_kind(REPARSE | DIR_, 0x9000001Au) == BYN_FS_ENTRY_DIRECTORY, "cloud placeholder folder");
    check(byn_fs_win_entry_kind(REPARSE, 0x80000013u) == BYN_FS_ENTRY_FILE, "deduplicated file");
    check(byn_fs_win_entry_kind(DIR_, 0xA000000Cu) == BYN_FS_ENTRY_DIRECTORY, "a tag without the reparse attribute");

    check(byn_fs_size_i64(0) == 0, "size 0");
    check(byn_fs_size_i64(5) == 5, "size 5");
    check(byn_fs_size_i64((uint64_t)INT64_MAX) == INT64_MAX, "size INT64_MAX");
    check(byn_fs_size_i64((uint64_t)INT64_MAX + 1) == INT64_MAX, "size one past INT64_MAX");
    check(byn_fs_size_i64(UINT64_MAX) == INT64_MAX, "size UINT64_MAX");
    if (!failed) printf("ok\n");
    return 0;
}

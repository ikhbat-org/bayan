/* `Fs.entries` record parts (docs/design/2026-12-17-std-dir-entries.md): a Windows entry's kind from its attributes
 * and reparse tag (only a symbolic link or a junction is `.symlink`; an AF_UNIX socket or a WSL fifo or device is
 * `.other`; another reparse point is its file or folder), and a byte count past INT64_MAX saturating; `Fs.info`'s Windows
 * kinds, and the target `Fs.readLink` takes from a Windows reparse buffer. The helpers are private to the runtime, so this driver includes bayan-rt.c (with BYN_RT_WIN_TEST, which builds the Windows
 * classification on every system) and is built alone. Prints "ok", else one line per failed check. */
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

/* Whether a reparse buffer with `tag`, its flags word (a symbolic link's) and the substitute name `name`, cut to `n` bytes when
 * `n` is not 0, gives the target `want`; NULL for none. */
static int target(uint32_t tag, uint32_t flags, const char* name, size_t n, const char* want) {
    uint8_t b[512] = {0};
    size_t base = tag == 0xA000000Cu ? 20 : 16, len = strlen(name);
    for (int i = 0; i < 4; i++) b[i] = (uint8_t)(tag >> (8 * i));
    b[8] = 4; /* the substitute name starts after two units of another one */
    b[10] = (uint8_t)(2 * len);
    if (base == 20) b[16] = (uint8_t)flags;
    for (size_t i = 0; i < len; i++) b[base + 4 + 2 * i] = (uint8_t)name[i];
    uint16_t out[256];
    int64_t got = byn_fs_win_link_target(b, n ? n : base + 4 + 2 * len, out);
    if (!want) return got == -1;
    if (got != (int64_t)strlen(want)) return 0;
    for (int64_t i = 0; i < got; i++)
        if (out[i] != (uint16_t)want[i]) return 0;
    return 1;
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

    check(byn_fs_win_file_kind(NORMAL, 0) == BYN_FS_FILE, "info: plain file");
    check(byn_fs_win_file_kind(DIR_, 0) == BYN_FS_DIRECTORY, "info: plain folder");
    check(byn_fs_win_file_kind(REPARSE | DIR_, 0xA0000003u) == BYN_FS_SYMLINK, "info: junction");
    check(byn_fs_win_file_kind(REPARSE, 0x80000023u) == BYN_FS_SOCKET, "info: AF_UNIX socket");
    check(byn_fs_win_file_kind(REPARSE, 0x80000024u) == BYN_FS_FIFO, "info: WSL fifo");
    check(byn_fs_win_file_kind(REPARSE, 0x80000025u) == BYN_FS_CHARACTER_DEVICE, "info: WSL character device");
    check(byn_fs_win_file_kind(REPARSE, 0x80000026u) == BYN_FS_BLOCK_DEVICE, "info: WSL block device");
    check(byn_fs_win_file_kind(DEVICE, 0) == BYN_FS_OTHER, "info: device");

    enum { ABSOLUTE_ = 0, RELATIVE_ = 1 }; /* wingdi.h defines both names without the underscore */
    const uint32_t link = 0xA000000Cu, junction = 0xA0000003u;
    check(target(link, RELATIVE_, "..\\a\\b", 0, "..\\a\\b"), "link: relative");
    check(target(link, ABSOLUTE_, "\\??\\C:\\x", 0, "C:\\x"), "link: a drive");
    check(target(link, ABSOLUTE_, "\\??\\UNC\\server\\share", 0, "\\\\server\\share"), "link: a share");
    check(target(junction, 0, "\\??\\C:\\folder", 0, "C:\\folder"), "junction: a drive");
    check(target(junction, 0, "\\??\\Volume{12}\\", 0, "\\\\?\\Volume{12}\\"), "junction: a volume");
    check(target(link, RELATIVE_, "", 0, ""), "link: empty");
    check(target(link, RELATIVE_, "abcdef", 26, NULL), "link: a name past the buffer");
    check(target(0x80000023u, 0, "abc", 0, NULL), "another reparse point");

    check(byn_fs_size_i64(0) == 0, "size 0");
    check(byn_fs_size_i64(5) == 5, "size 5");
    check(byn_fs_size_i64((uint64_t)INT64_MAX) == INT64_MAX, "size INT64_MAX");
    check(byn_fs_size_i64((uint64_t)INT64_MAX + 1) == INT64_MAX, "size one past INT64_MAX");
    check(byn_fs_size_i64(UINT64_MAX) == INT64_MAX, "size UINT64_MAX");
    if (!failed) printf("ok\n");
    return 0;
}

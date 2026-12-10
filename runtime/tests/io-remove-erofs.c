/* `Io.remove` on a read-only file system (todo LOW 012 T20 review r1, POSIX): as .NET's Unix `FileSystem.DeleteFile`, an
 * EROFS from unlink is no error when the path does not exist (stat and lstat fail with ENOENT), and the EROFS error otherwise. This
 * driver defines `unlink` itself, failing every call with EROFS, so the runtime's call lands here. Prints one line per
 * case, the IoError code, then "ok". */
#if defined(__linux__) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700
#endif
#include "bayan-rt.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int unlink(const char* path) {
    (void)path;
    errno = EROFS;
    return -1;
}

static int failed;

static void row(const char* label, const char* path, uint32_t want) {
    uint32_t got = byn_io_remove((byn_str){(const uint8_t*)path, (int64_t)strlen(path)});
    printf("%s %u\n", label, (unsigned)got);
    if (got != want) failed = 1;
}

int main(void) {
    char dir[] = "erofs.XXXXXX";
    if (!mkdtemp(dir)) return 2;
    char file[64], missing[64], deep[64], trailing[64], dangling[64];
    snprintf(file, sizeof file, "%s/present", dir);
    snprintf(missing, sizeof missing, "%s/missing", dir);
    snprintf(deep, sizeof deep, "%s/no-dir/missing", dir);
    snprintf(trailing, sizeof trailing, "%s/missing/", dir);
    snprintf(dangling, sizeof dangling, "%s/dangling", dir);
    FILE* f = fopen(file, "wb");
    if (!f) return 2;
    fclose(f);
    if (symlink("no-such-target", dangling) != 0) return 2;
    row("missing", missing, 0);
    row("missing-parent", deep, 0);
    row("missing-trailing", trailing, 0);
    row("present", file, BYN_IO_OTHER);
    row("directory", dir, BYN_IO_OTHER);
    /* a dangling link exists (stat fails, lstat does not): the EROFS stands, as .NET's LStat fallback in FileExists */
    row("dangling-link", dangling, BYN_IO_OTHER);
    remove(file);
    remove(dangling);
    rmdir(dir);
    if (!failed) printf("ok\n");
    return failed;
}

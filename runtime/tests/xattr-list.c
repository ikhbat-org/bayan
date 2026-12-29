/* `byn_fs_xattr_list` sets both results before it can fail: after an error (a NUL in the path; a missing path, which a system
 * without extended attributes answers with `unsupported`) the list is empty, not what the caller's variables held. */
#include "bayan-rt.h"
#include <stdio.h>
#include <string.h>

int main(void) {
    const char* paths[] = {"a\0b", "/no/such/file-for-xattr-list"};
    const size_t lengths[] = {3, strlen("/no/such/file-for-xattr-list")};
    int failed = 0;
    for (int i = 0; i < 2; i++) {
        byn_str old = {0};
        byn_str* names = &old;
        int64_t n = 7;
        uint32_t err = byn_fs_xattr_list((byn_str){(const uint8_t*)paths[i], (int64_t)lengths[i]}, &names, &n, byn_context);
        if (err == 0 || names != NULL || n != 0) {
            printf("path %d: error %u, %lld names\n", i, err, (long long)n);
            failed = 1;
        }
    }
    if (!failed) printf("ok\n");
    return failed;
}

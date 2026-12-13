/* The process ceiling (plan 033): byn_mem_parse reads $BAYAN_MAX_MEMORY values as bytes, a malformed one as the 4 GiB
 * default with ok 0; byn_mem_footprint reads a positive footprint on this OS. byn_mem_parse is static, so this driver
 * includes bayan-rt.c and is built alone. Prints one line per value, `<value>|<bytes> <ok>`, then the footprint line. */
#include "bayan-rt.c"
#include <stdio.h>

int main(void) {
    const char* values[] = {"4G", "64m", "1024", "0", "12X", "", "2k", "1g", "G", "-1", "4GB", " 4G",
                            "9223372036854775807", "9223372036854775808", "8589934591G", "8589934592G"};
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        bool ok;
        int64_t n = byn_mem_parse(values[i], &ok);
        printf("%s|%lld %d\n", values[i], (long long)n, ok ? 1 : 0);
    }
    bool ok;
    int64_t unset = byn_mem_parse(NULL, &ok);
    printf("null|%lld %d\n", (long long)unset, ok ? 1 : 0);
    printf("footprint positive %d\n", byn_mem_footprint() > 0 ? 1 : 0);
    /* Review 2026-12-13: an intern that allocates past the limit does not check it under byn_sym_lock, where the panic
     * would leave the lock held for every later intern. The check runs at the next allocation outside the lock. */
    byn_atomic_store(&byn_mem_limit, 1);
    static uint8_t big[8192];
    byn_sym s = byn_sym_intern((byn_str){big, (int64_t)sizeof big});
    printf("interned past the limit %d\n", byn_sym_text(s).len == (int64_t)sizeof big ? 1 : 0);
    return 0;
}

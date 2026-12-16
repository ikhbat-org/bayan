/* The process ceiling (plan 033): byn_mem_parse reads $BAYAN_MAX_MEMORY values as bytes, a malformed one as the 4 GiB
 * default with ok 0; byn_mem_footprint reads a positive footprint on this OS. byn_mem_parse is static, so this driver
 * includes bayan-rt.c and is built alone. Prints one line per value, `<value>|<bytes> <ok>`, then the footprint line.
 * Plan 036: then one line per precedence case, `<case> <limit>`: Memory.setLimit over $BAYAN_MAX_MEMORY over the baked
 * `memoryLimit` over 4 GiB. */
#include "bayan-rt.c"
#include <stdio.h>

/* $BAYAN_MAX_MEMORY set to `value`, or unset for NULL. */
static void put(const char* value) {
#ifdef _WIN32
    _putenv_s("BAYAN_MAX_MEMORY", value ? value : "");
#else
    if (value) setenv("BAYAN_MAX_MEMORY", value, 1);
    else unsetenv("BAYAN_MAX_MEMORY");
#endif
}

/* The limit a fresh process resolves with $BAYAN_MAX_MEMORY `env` and the baked `baked` (-1 for none). */
static long long fresh(const char* env, int64_t baked) {
    put(env);
    byn_mem_baked = -1;
    byn_mem_limit = -1;
    byn_mem_by_call = 0;
    if (baked >= 0) byn_mem_bake(baked);
    return (long long)byn_mem_get_limit();
}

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
    printf("default %lld\n", fresh(NULL, -1));
    printf("baked %lld\n", fresh(NULL, (int64_t)1 << 30));
    printf("baked off %lld\n", fresh(NULL, 0));
    printf("empty env, baked %lld\n", fresh("", (int64_t)1 << 30));
    printf("env over baked %lld\n", fresh("64M", (int64_t)1 << 30));
    printf("env 0 over baked %lld\n", fresh("0", (int64_t)1 << 30));
    printf("malformed env, baked %lld\n", fresh("12X", (int64_t)1 << 30));
    fresh("64M", (int64_t)1 << 30);
    byn_mem_set_limit((int64_t)32 << 20);
    printf("setLimit over env %lld by call %d\n", (long long)byn_mem_get_limit(), (int)byn_mem_by_call);
    byn_mem_set_limit(0);
    printf("setLimit 0 %lld\n", (long long)byn_mem_get_limit());
    put(NULL);
    /* Review 2026-12-13: an intern that allocates past the limit does not check it under byn_sym_lock, where the panic
     * would leave the lock held for every later intern. The check runs at the next allocation outside the lock. */
    byn_atomic_store(&byn_mem_limit, 1);
    static uint8_t big[8192];
    byn_sym s = byn_sym_intern((byn_str){big, (int64_t)sizeof big});
    printf("interned past the limit %d\n", byn_sym_text(s).len == (int64_t)sizeof big ? 1 : 0);
    return 0;
}

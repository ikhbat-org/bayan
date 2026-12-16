/* byn_rt_executable_path in this driver: true, a path ending in the driver's own name, absolute (on POSIX `/` first and
 * equal to realpath(argv[0])), and true again with a NULL `out`. Prints "ok", else one line per failed check. */
#if !defined(_WIN32) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 700 /* realpath under -std=c11: glibc hides it under _POSIX_C_SOURCE alone */
#endif
#include "bayan-rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;

static void fail(const char* what) {
    printf("%s\n", what);
    failed = 1;
}

int main(int argc, char** argv) {
    (void)argc;
    byn_arena* arena = byn_arena_new();
    byn_alloc* alloc = byn_arena_alloc(arena);
    byn_str p = {NULL, 0};
    if (!byn_rt_executable_path(&p, alloc)) {
        fail("no path");
        byn_arena_free(arena);
        return 0;
    }
    const char* name = "executable-path.exe";
    size_t nn = strlen(name);
    if (p.len < (int64_t)nn || memcmp(p.ptr + p.len - nn, name, nn) != 0) fail("not the driver's name");
#ifdef _WIN32
    if (p.len < 3 || p.ptr[1] != ':' || (p.ptr[2] != '\\' && p.ptr[2] != '/')) {
        if (!(p.len >= 2 && p.ptr[0] == '\\' && p.ptr[1] == '\\')) fail("not absolute");
    }
#else
    if (p.ptr[0] != '/') fail("not absolute");
    char* real = realpath(argv[0], NULL);
    if (!real || (int64_t)strlen(real) != p.len || memcmp(real, p.ptr, (size_t)p.len) != 0) fail("not realpath(argv[0])");
    free(real);
#endif
    if (!byn_rt_executable_path(NULL, alloc)) fail("NULL out");
    if (!failed) printf("ok\n");
    byn_arena_free(arena);
    return 0;
}

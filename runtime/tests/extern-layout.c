/* Spec §18 `@cLayout`: the struct text the emitter writes for a `@cLayout` struct (fields in declared order, the C type of
 * each) has the size, alignment and field offsets of the libc struct it stands for, so it passes and returns by value. */
#include "bayan-rt.h"
#include <stdalign.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* As emitted for run/extern-c-layout.byn and diag/extern-c-clean.byn. */
typedef struct bynt_main__DivT bynt_main__DivT;
struct bynt_main__DivT {
    int quot;
    int rem;
};
typedef struct bynt_main__LdivT bynt_main__LdivT;
struct bynt_main__LdivT {
    long quot;
    long rem;
};
typedef struct bynt_main__Timespec bynt_main__Timespec;
struct bynt_main__Timespec {
    long tvSec;
    long tvNsec;
};

#define SAME(a, b, fa, fb) \
    (sizeof(a) == sizeof(b) && alignof(a) == alignof(b) && offsetof(a, fa) == offsetof(b, fb))

int main(void) {
    int ok = SAME(bynt_main__DivT, div_t, quot, quot) && SAME(bynt_main__DivT, div_t, rem, rem)
        && SAME(bynt_main__LdivT, ldiv_t, quot, quot) && SAME(bynt_main__LdivT, ldiv_t, rem, rem);
#ifndef _WIN32
    /* Windows' `time_t` tv_sec is 64 bits beside a 32-bit `long`: a `c_long` field matches it on Unix only. */
    ok = ok && SAME(bynt_main__Timespec, struct timespec, tvSec, tv_sec)
        && SAME(bynt_main__Timespec, struct timespec, tvNsec, tv_nsec);
#endif
    if (!ok) {
        printf("different: div_t %zu/%zu, ldiv_t %zu/%zu\n", sizeof(bynt_main__DivT), alignof(bynt_main__DivT),
            sizeof(bynt_main__LdivT), alignof(bynt_main__LdivT));
        return 0;
    }
    printf("ok\n");
    return 0;
}

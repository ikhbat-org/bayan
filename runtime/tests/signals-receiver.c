/* §13.11 `Signals`, runtime half (runtime 34): a receiver's cases arrive as pending bits, repeats coalesce, a second
 * claim is refused, and closing restores the previous disposition. POSIX only. */
#if !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L /* struct sigaction under -std=c11 */
#endif
#include "bayan-rt.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>

#ifndef SIGWINCH
#define SIGWINCH 28
#endif

int main(void) {
    byn_sigrecv* r = NULL;
    uint32_t st = byn_signals_open((1u << 0) | (1u << 4), 16, &r, NULL, 0); /* resize, terminate */
    printf("open %d %d\n", r != NULL, st == BYN_IO_ALREADY_EXISTS);
    raise(SIGWINCH);
    raise(SIGWINCH);
    int64_t a = byn_sigrecv_take(r);
    int64_t b = byn_sigrecv_take(r);
    printf("resize %lld then %lld\n", (long long)a, (long long)b);
    raise(SIGTERM); /* claimed: no exit */
    printf("terminate %lld\n", (long long)byn_sigrecv_take(r));
    byn_sigrecv* r2 = NULL;
    st = byn_signals_open(1u << 4, 16, &r2, NULL, 0);
    printf("second %d %d\n", r2 != NULL, st == BYN_IO_ALREADY_EXISTS);
    byn_sigrecv_close(r);
    struct sigaction now;
    sigaction(SIGTERM, NULL, &now);
    printf("restored %d\n", now.sa_handler == SIG_DFL);
    return 0;
}

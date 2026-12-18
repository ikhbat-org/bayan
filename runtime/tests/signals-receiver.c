/* §13.10 `Signals`, runtime half (runtime 34): a receiver's cases arrive as pending bits, repeats coalesce, a second
 * claim is refused, and closing restores the previous disposition. POSIX only. */
#include "bayan-rt.h"
#include <signal.h>
#include <stdio.h>
#include <string.h>

#ifndef SIGWINCH
#define SIGWINCH 28
#endif

int main(void) {
    int32_t already = 0;
    const int64_t cases[2] = {0, 4}; /* resize, terminate */
    byn_sigrecv* r = byn_signals_open(cases, 2, 16, &already);
    printf("open %d %d\n", r != NULL, already);
    raise(SIGWINCH);
    raise(SIGWINCH);
    int64_t a = byn_sigrecv_take(r);
    int64_t b = byn_sigrecv_take(r);
    printf("resize %lld then %lld\n", (long long)a, (long long)b);
    raise(SIGTERM); /* claimed: no exit */
    printf("terminate %lld\n", (long long)byn_sigrecv_take(r));
    const int64_t again[1] = {4};
    byn_sigrecv* r2 = byn_signals_open(again, 1, 16, &already);
    printf("second %d %d\n", r2 != NULL, already);
    byn_sigrecv_close(r);
    struct sigaction now;
    sigaction(SIGTERM, NULL, &now);
    printf("restored %d\n", now.sa_handler == SIG_DFL);
    return 0;
}

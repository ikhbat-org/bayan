/* Linked into every program filc.sh builds (cc-wrap.sh $HARDEN_LINK_ONLY). Fil-C's libc turns abort() into a Fil-C panic
 * ("filc user error: abort() called", a stack trace, "filc panic: user thwarted themselves.") ending in SIGTRAP, exit 133, where a
 * native build dies of SIGABRT, exit 134, with no extra text. A Bayan panic or trap ends in abort(), so without this every case
 * expecting 134 differs from its golden .stderr and .exitcode. This abort() dies of SIGABRT as natively. Fil-C's own safety
 * errors do not go through abort() and keep their "filc safety error" text and exit 133 (filc.sh counts them as findings). */
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>

void abort(void) {
    signal(SIGABRT, SIG_DFL);
    raise(SIGABRT);
    _exit(134);
}

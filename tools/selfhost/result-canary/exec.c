/* The exec canary's probe (spec 020 T12, R19): execs itself once, so the trace holds the execve of its own absolute
 * path. argv[1] is the scratch directory; the second run (argv[2]) stops there. */
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 2) { return 2; }
    if (argc > 2) { return 0; }
    if (chdir(argv[1]) != 0) { return 1; }
    execl(argv[0], argv[0], argv[1], "done", (char *)0);
    return 1;
}

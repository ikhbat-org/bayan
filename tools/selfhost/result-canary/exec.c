/* The exec canary's probe (spec 020 T12, R19): execs the second binary the canary built (argv[2]) under its own name,
 * so the trace holds an execve of a path the launch line never printed — the launch execve of this probe alone would
 * satisfy an assert on the probe's own path. argv[1] is the scratch directory; the second binary stops there. */
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 3) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    execl(argv[2], argv[2], argv[1], (char *)0);
    return 1;
}

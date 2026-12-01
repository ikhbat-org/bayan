/* The exec canary's second binary (spec 020 T12, R19), built under a name the launch line never prints: the probe
 * execs it, so the trace holds an execve of this path after the launch one, and an assert on it fails a parse that
 * drops every later execve. argv[1] is the scratch directory, and it moves there first like every probe. */
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    return 0;
}

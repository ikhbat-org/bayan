/* The zig-static child canary's parent (spec 020 T12, R19): forks and execs the child binary the canary built with
 * zig cc -static (argv[2]), a program with no dynamic loader and no system C library, so the trace holds a static
 * child's own open. */
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc < 3) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    if (fork() == 0) {
        execl(argv[2], argv[2], argv[1], (char *)0);
        _exit(1);
    }
    if (wait(0) < 0) { return 1; }
    return 0;
}

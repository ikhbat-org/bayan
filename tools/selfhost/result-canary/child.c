/* The child canary's probe (spec 020 T12, R19): a forked child reads a file only it reads, so the trace holds that
 * read under the child's pid, prefixed the way strace -f -o prefixes every line. */
#include <fcntl.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char path[4096];
    int status = 0;
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(path, sizeof(path), "%s/child-only", argv[1]);
    if (fork() == 0) {
        char byte;
        int fd = open(path, O_RDONLY);
        if (fd < 0) { _exit(1); }
        if (read(fd, &byte, 1) != 1) { _exit(1); }
        close(fd);
        _exit(0);
    }
    if (wait(&status) < 0) { return 1; }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) { return 1; }
    return 0;
}

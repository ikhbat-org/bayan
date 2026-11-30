/* The relative-open-after-chdir-in-a-child canary's probe (spec 020 T12, R19): a forked child changes its working
 * directory and opens a relative path, so the trace holds that read resolved against the child's own directory. */
#include <fcntl.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char sub[4096];
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(sub, sizeof(sub), "%s/sub", argv[1]);
    if (fork() == 0) {
        char byte;
        int fd;
        if (chdir(sub) != 0) { _exit(1); }
        fd = open("target", O_RDONLY);
        if (fd < 0) { _exit(1); }
        if (read(fd, &byte, 1) != 1) { _exit(1); }
        close(fd);
        _exit(0);
    }
    if (wait(0) < 0) { return 1; }
    return 0;
}

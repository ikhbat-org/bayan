/* The relative-open-after-chdir-in-a-child canary's probe (spec 020 T12, R19): the forked child reads a relative path
 * against the working directory it inherited across the fork before it moves anywhere, then changes its working
 * directory and opens a relative path again; the parent, after the child has moved, opens a relative path of its own,
 * which must resolve against the parent's directory, not the child's. */
#include <fcntl.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char sub[4096];
    char byte;
    int status = 0;
    int fd;
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(sub, sizeof(sub), "%s/sub", argv[1]);
    if (fork() == 0) {
        fd = open("inherited", O_RDONLY);
        if (fd < 0) { _exit(1); }
        if (read(fd, &byte, 1) != 1) { _exit(1); }
        close(fd);
        if (chdir(sub) != 0) { _exit(1); }
        fd = open("target", O_RDONLY);
        if (fd < 0) { _exit(1); }
        if (read(fd, &byte, 1) != 1) { _exit(1); }
        close(fd);
        _exit(0);
    }
    if (wait(&status) < 0) { return 1; }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) { return 1; }
    fd = open("parent-only", O_RDONLY);
    if (fd < 0) { return 1; }
    if (read(fd, &byte, 1) != 1) { return 1; }
    close(fd);
    return 0;
}

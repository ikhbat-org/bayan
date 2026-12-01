/* The link canary's probe (spec 020 T12, R19): reads the symlink the canary made with readlink and opens the file
 * through it, so the trace holds the link's absolute path as reads. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char path[4096];
    char target[4096];
    char byte;
    int fd;
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(path, sizeof(path), "%s/link", argv[1]);
    if (readlink(path, target, sizeof(target) - 1) < 0) { return 1; }
    fd = open(path, O_RDONLY);
    if (fd < 0) { return 1; }
    if (read(fd, &byte, 1) != 1) { return 1; }
    close(fd);
    return 0;
}

/* The openat-relative-to-a-directory-fd canary's probe (spec 020 T12, R19): opens the directory the canary made,
 * then opens the file in it through that directory fd, so the trace holds the read at its absolute path. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char dir[4096];
    char byte;
    int dfd;
    int fd;
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(dir, sizeof(dir), "%s/dir", argv[1]);
    dfd = open(dir, O_RDONLY | O_DIRECTORY);
    if (dfd < 0) { return 1; }
    fd = openat(dfd, "file", O_RDONLY);
    if (fd < 0) { return 1; }
    if (read(fd, &byte, 1) != 1) { return 1; }
    close(fd);
    close(dfd);
    return 0;
}

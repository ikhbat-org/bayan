/* The read canary's probe (spec 020 T12, R19): moves to the scratch directory argv[1] and reads one byte of the file
 * the canary placed there. Nothing else, so the trace of the run holds that one read. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char path[4096];
    char byte;
    int fd;
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(path, sizeof(path), "%s/file", argv[1]);
    fd = open(path, O_RDONLY);
    if (fd < 0) { return 1; }
    if (read(fd, &byte, 1) != 1) { return 1; }
    close(fd);
    return 0;
}

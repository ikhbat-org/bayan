/* The zig-static child canary's child (spec 020 T12, R19), built with `zig cc -static` (else `zig cc -target
 * x86_64-linux-musl`): no dynamic loader, no system C library, its own raw system calls. Reads one byte of the file
 * the canary placed in the scratch directory argv[1]. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char path[4096];
    char byte;
    int fd;
    if (argc < 2) { return 2; }
    snprintf(path, sizeof(path), "%s/static-only", argv[1]);
    fd = open(path, O_RDONLY);
    if (fd < 0) { return 1; }
    if (read(fd, &byte, 1) != 1) { return 1; }
    close(fd);
    return 0;
}

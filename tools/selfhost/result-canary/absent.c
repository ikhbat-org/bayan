/* The absent canary's probe (spec 020 T12, R19): opens a path the canary never made, so the trace holds its failed
 * lookup, a -1 ENOENT of an absolute path. */
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char path[4096];
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(path, sizeof(path), "%s/missing", argv[1]);
    if (open(path, O_RDONLY) >= 0) { return 1; }
    return 0;
}

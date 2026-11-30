/* The listing canary's probe (spec 020 T12, R19): lists the directory the canary made, so the trace holds its
 * openat(O_DIRECTORY) and the getdents64 that reads it. */
#include <dirent.h>
#include <stdio.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char path[4096];
    DIR *dir;
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    snprintf(path, sizeof(path), "%s/dir", argv[1]);
    dir = opendir(path);
    if (dir == 0) { return 1; }
    while (readdir(dir) != 0) { }
    closedir(dir);
    return 0;
}

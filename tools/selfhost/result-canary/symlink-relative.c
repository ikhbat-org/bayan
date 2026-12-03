/* The read-through-a-relative-symlink canary's probe (spec 020 T12, R19): opens the link by its relative name, the
 * link's own target relative too, so the trace holds the read of the link's absolute path. */
#include <fcntl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char byte;
    int fd;
    if (argc < 2) { return 2; }
    if (chdir(argv[1]) != 0) { return 1; }
    fd = open("rel-link", O_RDONLY);
    if (fd < 0) { return 1; }
    if (read(fd, &byte, 1) != 1) { return 1; }
    close(fd);
    return 0;
}

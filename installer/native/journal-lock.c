#define _XOPEN_SOURCE 600
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int open_guard(const char *path)
{
    char target;
    int fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd >= 0 || errno != EEXIST)
        return fd;

    /* QNX 6.5 has no O_NOFOLLOW. Only reuse a guard with a non-link name.
       No publisher replaces a guard inode, including after an interruption. */
    if (readlink(path, &target, 1) >= 0) {
        errno = EINVAL;
        return -1;
    }
    if (errno != EINVAL)
        return -1;
    return open(path, O_RDWR | O_NONBLOCK);
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "check") == 0)
        return 0;

    if (argc == 4 && strcmp(argv[1], "publish") == 0) {
        int record = open(argv[2], O_RDWR);
        if (record < 0 || fsync(record) != 0) {
            perror("Could not sync the private install journal");
            return 1;
        }
        /* The whole record becomes visible in one step. On fs-qnx6, fsync of
           any file snapshots the filesystem, including the new directory entry. */
        if (link(argv[2], argv[3]) != 0 || fsync(record) != 0) {
            perror("Could not publish the install journal");
            return 1;
        }
        return 0;
    }

    if (argc >= 4 && strcmp(argv[1], "guard") == 0) {
        /* This inode is permanent. Never move or unlink it during cleanup. */
        int fd = open_guard(argv[2]);
        if (fd < 0) {
            perror("Could not open the publisher guard");
            return 1;
        }
        if (lockf(fd, F_TLOCK, 0) != 0) {
            if (errno == EACCES || errno == EAGAIN)
                fputs("Another installer is still active.\n", stderr);
            else
                perror("Could not lock the publisher guard");
            return 1;
        }
        /* POSIX record locks survive exec, and are released when the shell exits. */
        execv(argv[3], argv + 3);
        perror("Could not start the guarded transaction");
        return 1;
    }

    fputs("Usage: supralink-journal-lock check | publish SOURCE DEST | guard FILE COMMAND [ARG ...]\n", stderr);
    return 2;
}

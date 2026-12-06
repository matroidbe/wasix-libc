#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>

_Static_assert(SYNC_FILE_RANGE_WAIT_BEFORE == 1, "WAIT_BEFORE ABI bit changed");
_Static_assert(SYNC_FILE_RANGE_WRITE == 2, "WRITE ABI bit changed");
_Static_assert(SYNC_FILE_RANGE_WAIT_AFTER == 4, "WAIT_AFTER ABI bit changed");

static int expect_einval(int fd, off_t offset, off_t len, unsigned flags,
                         const char *label)
{
    errno = 0;
    if (sync_file_range(fd, offset, len, flags) != -1 || errno != EINVAL) {
        fprintf(stderr, "%s: expected EINVAL, got errno=%d\n", label, errno);
        return -1;
    }
    return 0;
}

int main(void)
{
    static const char path[] = "wasix-libc-sync-file-range-test.dat";
    char page[4096] = {1};
    int fd;

    unlink(path);
    fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        perror("open");
        return 1;
    }
    if (write(fd, page, sizeof(page)) != (ssize_t)sizeof(page)) {
        perror("write");
        return 2;
    }

    if (sync_file_range(fd, 0, sizeof(page), SYNC_FILE_RANGE_WRITE) < 0) {
        perror("sync_file_range WRITE");
        return 3;
    }
    if (sync_file_range(fd, 0, sizeof(page),
                        SYNC_FILE_RANGE_WAIT_BEFORE |
                            SYNC_FILE_RANGE_WRITE |
                            SYNC_FILE_RANGE_WAIT_AFTER) < 0) {
        perror("sync_file_range full combination");
        return 4;
    }
    if (sync_file_range(fd, 0, 0, 0) < 0) {
        perror("sync_file_range through EOF no-op");
        return 5;
    }
    if (sync_file_range(fd, INT64_MAX - 1, 1, 0) < 0) {
        perror("sync_file_range maximum finite range");
        return 6;
    }

    if (expect_einval(-1, 0, 0, 8, "unknown flags before import") < 0 ||
        expect_einval(fd, -1, 0, 0, "negative offset before import") < 0 ||
        expect_einval(fd, 0, -1, 0, "negative length before import") < 0 ||
        expect_einval(fd, INT64_MAX, 1, 0, "overflow before import") < 0 ||
        expect_einval(fd, INT64_MAX - 1, 2, 0, "overflow before import") < 0) {
        return 7;
    }

    /* flags=0 is legal but must still validate the descriptor in the host. */
    errno = 0;
    if (sync_file_range(-1, 0, 0, 0) != -1 || errno != EBADF) {
        fprintf(stderr, "flags=0 did not delegate: errno=%d\n", errno);
        return 8;
    }

    if (close(fd) < 0) {
        perror("close");
        return 9;
    }
    unlink(path);
    return 0;
}

#define _GNU_SOURCE

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>

int32_t __imported_oliphaunt_postmaster_v1_fd_sync_range(
    int32_t fd, int64_t offset, int64_t nbytes, int32_t flags) __attribute__((
    __import_module__("oliphaunt_postmaster_v1"),
    __import_name__("fd_sync_range")));

int sync_file_range(int fd, off_t offset, off_t nbytes, unsigned flags)
{
    const unsigned valid_flags = SYNC_FILE_RANGE_WAIT_BEFORE |
                                 SYNC_FILE_RANGE_WRITE |
                                 SYNC_FILE_RANGE_WAIT_AFTER;
    int32_t error;

    /* Linux requires a representable exclusive end; nbytes=0 means EOF. */
    if (offset < 0 || nbytes < 0 || (flags & ~valid_flags) != 0 ||
        (nbytes > 0 && offset > INT64_MAX - nbytes)) {
        errno = EINVAL;
        return -1;
    }

    error = __imported_oliphaunt_postmaster_v1_fd_sync_range(
        (int32_t)fd, (int64_t)offset, (int64_t)nbytes, (int32_t)flags);
    if (error != 0) {
        errno = error;
        return -1;
    }
    return 0;
}

// Userspace emulation of mmap and munmap. Restrictions apply.
//
// This is meant to be complete enough to be compatible with code that uses
// mmap for simple file I/O. It just allocates memory with malloc and reads
// and writes data with pread and pwrite.

#ifdef __wasilibc_unmodified_upstream
#define _WASI_EMULATED_MMAN
#else
#define _WASI_EMULATED_MMAN 1
#endif
#include <stdlib.h>
#include <errno.h>
#include <unistd.h>
#include <string.h>
#include <stdint.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <wasi/api.h>

#define RUNTIME_MMAP_ALIGN ((size_t) 65536)

int32_t __imported_wasix_32v1_mem_mmap(int32_t arg0, int32_t arg1,
                                        int32_t arg2, int32_t arg3,
                                        int32_t arg4, int64_t arg5,
                                        int32_t arg6) __attribute__((
    __import_module__("wasix_32v1"),
    __import_name__("mem_mmap")
));

int32_t __imported_wasix_32v1_mem_munmap(int32_t arg0, int32_t arg1) __attribute__((
    __import_module__("wasix_32v1"),
    __import_name__("mem_munmap")
));

int32_t __imported_wasix_32v1_mem_msync(int32_t arg0, int32_t arg1,
                                        int32_t arg2) __attribute__((
    __import_module__("wasix_32v1"),
    __import_name__("mem_msync")
));

struct map {
    void *addr;
    int prot;
    int flags;
    off_t offset;
    size_t length;
    int fd;
    struct map *next;
};

/* Runtime-backed mappings live only in Wasmer's authoritative interval
   registry. This guest list is solely for malloc-backed legacy emulation. */
static struct map *legacy_maps;
static pthread_mutex_t maps_lock = PTHREAD_MUTEX_INITIALIZER;

static __wasi_errno_t runtime_mem_mmap(void *addr, size_t length, int prot,
                                       int flags, int fd, off_t offset,
                                       void **ret_addr) {
    uintptr_t out = 0;
    int32_t ret = __imported_wasix_32v1_mem_mmap(
        (int32_t) (uintptr_t) addr,
        (int32_t) length,
        (int32_t) prot,
        (int32_t) flags,
        (int32_t) fd,
        (int64_t) offset,
        (int32_t) (uintptr_t) &out);
    *ret_addr = (void *) out;
    return (__wasi_errno_t) ret;
}

static __wasi_errno_t runtime_mem_munmap(void *addr, size_t length) {
    int32_t ret = __imported_wasix_32v1_mem_munmap(
        (int32_t) (uintptr_t) addr,
        (int32_t) length);
    return (__wasi_errno_t) ret;
}

static __wasi_errno_t runtime_mem_msync(void *addr, size_t length, int flags) {
    int32_t ret = __imported_wasix_32v1_mem_msync(
        (int32_t) (uintptr_t) addr,
        (int32_t) length,
        (int32_t) flags);
    return (__wasi_errno_t) ret;
}

static int range_end(void *addr, size_t length, uintptr_t *end) {
    return length != 0 &&
           !__builtin_add_overflow((uintptr_t) addr, length, end);
}

static struct map *find_overlapping_legacy_map_locked(
    void *addr, size_t length, struct map ***link_out) {
    uintptr_t start = (uintptr_t) addr;
    uintptr_t end;
    struct map **link = &legacy_maps;

    if (!range_end(addr, length, &end)) {
        return NULL;
    }

    while (*link != NULL) {
        uintptr_t map_start = (uintptr_t) (*link)->addr;
        uintptr_t map_end;

        if (!range_end((*link)->addr, (*link)->length, &map_end)) {
            /* Registry entries are validated before insertion. */
            abort();
        }
        if (start < map_end && map_start < end) {
            if (link_out) {
                *link_out = link;
            }
            return *link;
        }
        link = &(*link)->next;
    }

    return NULL;
}

static int map_contains(const struct map *map, void *addr, size_t length) {
    uintptr_t start = (uintptr_t) addr;
    uintptr_t end;
    uintptr_t map_start = (uintptr_t) map->addr;
    uintptr_t map_end;

    return range_end(addr, length, &end) &&
           range_end(map->addr, map->length, &map_end) &&
           start >= map_start && end <= map_end;
}

static int map_is_exact(const struct map *map, void *addr, size_t length) {
    return map->addr == addr && map->length == length;
}

static void remove_map_locked(struct map **link) {
    struct map *entry = *link;

    *link = entry->next;
}

static void *runtime_mmap(void *addr, size_t length, int prot, int flags,
                          int fd, off_t offset) {
    void *target = addr;
    void *mapped = NULL;
    int fixed = (flags & MAP_FIXED) != 0;
    __wasi_errno_t error;

    if (!fixed) {
        /*
         * Address selection belongs to the runtime. It atomically claims new
         * WebAssembly pages and returns their old end as the selected address.
         * Allocators claim only exact positive-sbrk return intervals. A
         * non-NULL POSIX hint is deliberately ignored rather than converted
         * into an unsafe fixed replacement.
         */
        target = NULL;
    } else if (((uintptr_t) target & (RUNTIME_MMAP_ALIGN - 1)) != 0) {
        errno = EINVAL;
        return MAP_FAILED;
    }

    /* The host remap is currently read/write. Reject weaker or broader
       protection contracts instead of silently violating them. */
    if (prot != (PROT_READ | PROT_WRITE)) {
        errno = EINVAL;
        return MAP_FAILED;
    }

    error = runtime_mem_mmap(target, length, prot, flags, fd, offset, &mapped);
    if (error != __WASI_ERRNO_SUCCESS) {
        errno = error;
        return MAP_FAILED;
    }
    if (mapped == NULL || (fixed && mapped != target)) {
        if (mapped != NULL) {
            runtime_mem_munmap(mapped, length);
        }
        errno = EINVAL;
        return MAP_FAILED;
    }

    return mapped;
}

void *mmap(void *addr, size_t length, int prot, int flags,
           int fd, off_t offset) {
    int runtime_candidate =
        (flags & MAP_TYPE) == MAP_SHARED && (flags & MAP_ANON) == 0;

    // Check for unsupported flags.
    if (((flags & MAP_TYPE) != MAP_PRIVATE &&
         (flags & MAP_TYPE) != MAP_SHARED) ||
        ((flags & MAP_FIXED) != 0 && !runtime_candidate) ||
#ifdef MAP_NORESERVE
        (flags & MAP_NORESERVE) != 0 ||
#endif
#ifdef MAP_GROWSDOWN
        (flags & MAP_GROWSDOWN) != 0 ||
#endif
#ifdef MAP_HUGETLB
        (flags & MAP_HUGETLB) != 0 ||
#endif
#ifdef MAP_FIXED_NOREPLACE
        (flags & MAP_FIXED_NOREPLACE) != 0 ||
#endif
        0)
    {
        errno = EINVAL;
        return MAP_FAILED;
    }

    // Check for unsupported protection requests.
    if (prot == PROT_NONE ||
#ifdef PROT_EXEC
        (prot & PROT_EXEC) != 0 ||
#endif
        0)
    {
        errno = EINVAL;
        return MAP_FAILED;
    }

    //  To be consistent with POSIX.
    if (length == 0) {
        errno = EINVAL;
        return MAP_FAILED;
    }

    if (runtime_candidate) {
        return runtime_mmap(addr, length, prot, flags, fd, offset);
    }

    // Check for integer overflow.
    size_t buf_len = 0;
    if (__builtin_add_overflow(length, sizeof(struct map), &buf_len)) {
        errno = ENOMEM;
        return MAP_FAILED;
    }

    // Allocate the memory.
    struct map *map = malloc(buf_len);
    if (!map) {
        errno = ENOMEM;
        return MAP_FAILED;
    }

    // Initialize the header.
    map->prot = prot;
    map->flags = flags;
    map->offset = offset;
    map->length = length;

    // Initialize the main memory buffer, either with the contents of a file,
    // or with zeros.
    addr = map + 1;
    if ((flags & MAP_ANON) == 0) {
        int new_fd = dup(fd);

        if (new_fd < 0) {
            errno = EINVAL;
            free(map);

            return MAP_FAILED;
        }

        map->fd = new_fd;

        char *body = (char *)addr;
        while (length > 0) {
            const ssize_t nread = pread(fd, body, length, offset);
            if (nread < 0) {
                if (errno == EINTR)
                    continue;
                close(new_fd);
                free(map);
                return MAP_FAILED;
            }
            if (nread == 0)
                break;
            length -= (size_t)nread;
            offset += (size_t)nread;
            body += (size_t)nread;
        }
    } else {
        map->fd = -1;
        memset(addr, 0, length);
    }

    map->addr = addr;
    pthread_mutex_lock(&maps_lock);
    if (find_overlapping_legacy_map_locked(addr, map->length, NULL) != NULL) {
        pthread_mutex_unlock(&maps_lock);
        if (map->fd >= 0) {
            close(map->fd);
        }
        free(map);
        errno = EINVAL;
        return MAP_FAILED;
    }
    map->next = legacy_maps;
    legacy_maps = map;
    pthread_mutex_unlock(&maps_lock);

    return addr;
}

static int legacy_msync(struct map *map, void *addr, size_t length) {
    uintptr_t delta = (uintptr_t) addr - (uintptr_t) map->addr;
    off_t map_offset;

    if (__builtin_add_overflow(map->offset, (off_t) delta, &map_offset)) {
        errno = EOVERFLOW;
        return -1;
    }

    if ((map->flags & MAP_SHARED) != 0 &&
        (map->flags & MAP_ANON) == 0 &&
        (map->prot & PROT_WRITE) != 0) {
        char *body = (char *) addr;

        while (length > 0) {
            const ssize_t nwrite = pwrite(map->fd, body, length, map_offset);

            if (nwrite > 0) {
                length -= (size_t) nwrite;
                map_offset += (size_t) nwrite;
                body += (size_t) nwrite;
            } else if (errno == EINTR) {
                continue;
            } else {
                return -1;
            }
        }
    }

    return 0;
}

int munmap(void *addr, size_t length) {
    struct map **link = NULL;
    struct map *map;
    __wasi_errno_t runtime_error = runtime_mem_munmap(addr, length);

    if (runtime_error == __WASI_ERRNO_SUCCESS) {
        return 0;
    }
    if (runtime_error != __WASI_ERRNO_NOENT) {
        errno = runtime_error;
        return -1;
    }

    pthread_mutex_lock(&maps_lock);
    map = find_overlapping_legacy_map_locked(addr, length, &link);
    if (map == NULL || !map_is_exact(map, addr, length)) {
        pthread_mutex_unlock(&maps_lock);
        errno = EINVAL;
        return -1;
    }

    // Write the data back to the backing file and close
    // the file handle
    if (map->fd >= 0) {
        if ((map->flags & MAP_SHARED) != 0 &&
            (map->prot & PROT_WRITE) != 0) {
            if (legacy_msync(map, addr, length) < 0) {
                pthread_mutex_unlock(&maps_lock);
                return -1;
            }
        }

        close(map->fd);
    }

    remove_map_locked(link);
    pthread_mutex_unlock(&maps_lock);

    // Release the memory.
    free(map);

    // Success!
    return 0;
}

int msync (void *addr, size_t length, int flags) {
    struct map *map;
    __wasi_errno_t runtime_error;

    if ((flags & ~(MS_ASYNC | MS_INVALIDATE | MS_SYNC)) != 0 ||
        ((flags & MS_ASYNC) != 0 && (flags & MS_SYNC) != 0)) {
        errno = EINVAL;
        return -1;
    }

    runtime_error = runtime_mem_msync(addr, length, flags);
    if (runtime_error == __WASI_ERRNO_SUCCESS) {
        return 0;
    }
    if (runtime_error != __WASI_ERRNO_NOENT) {
        errno = runtime_error;
        return -1;
    }

    pthread_mutex_lock(&maps_lock);
    map = find_overlapping_legacy_map_locked(addr, length, NULL);
    if (map == NULL) {
        pthread_mutex_unlock(&maps_lock);
        errno = ENOMEM;
        return -1;
    }
    if (!map_contains(map, addr, length)) {
        pthread_mutex_unlock(&maps_lock);
        errno = EINVAL;
        return -1;
    }

    int result = legacy_msync(map, addr, length);
    pthread_mutex_unlock(&maps_lock);
    return result;
}

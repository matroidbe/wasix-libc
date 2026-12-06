#include <sys/socket.h>
#include <__header_netinet_in.h>

#include <assert.h>
#include <wasi/api.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

int socket(int domain, int ty, int protocol) {
  int fd;
  int flags = ty & (SOCK_NONBLOCK | SOCK_CLOEXEC);
  ty &= ~(SOCK_NONBLOCK | SOCK_CLOEXEC);

  if (ty != SOCK_STREAM && ty != SOCK_DGRAM) {
    errno = EPROTONOSUPPORT;
    return -1;
  }

  if(!protocol) {
    switch (ty)
    {
    case SOCK_STREAM:
      protocol = IPPROTO_TCP;
      break;
    case SOCK_DGRAM:
      protocol = IPPROTO_UDP;
      break;
    }
  }
  __wasi_errno_t error = __wasi_sock_open(domain, ty, protocol, &fd);
  if (error != 0) {
    errno = error;
    return -1;
  }

  if ((flags & SOCK_CLOEXEC) != 0 && fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) {
    close(fd);
    return -1;
  }
  if ((flags & SOCK_NONBLOCK) != 0 && fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
    close(fd);
    return -1;
  }

  return fd;
}

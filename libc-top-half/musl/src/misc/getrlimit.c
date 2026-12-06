#include <sys/resource.h>
#include <errno.h>
#ifdef __wasilibc_unmodified_upstream
#include "syscall.h"
#else
#include <wasi/api.h>
#endif

#ifndef SYSCALL_RLIM_INFINITY
#define SYSCALL_RLIM_INFINITY RLIM_INFINITY
#endif

#define FIX(x) do{ if ((x)>=SYSCALL_RLIM_INFINITY) (x)=RLIM_INFINITY; }while(0)

int getrlimit(int resource, struct rlimit *rlim)
{
#ifdef __wasilibc_unmodified_upstream
	unsigned long k_rlim[2];
	int ret = syscall(SYS_prlimit64, 0, resource, 0, rlim);
	if (!ret) {
		FIX(rlim->rlim_cur);
		FIX(rlim->rlim_max);
	}
	if (!ret || errno != ENOSYS)
		return ret;
	if (syscall(SYS_getrlimit, resource, k_rlim) < 0)
		return -1;
	rlim->rlim_cur = k_rlim[0] == -1UL ? RLIM_INFINITY : k_rlim[0];
	rlim->rlim_max = k_rlim[1] == -1UL ? RLIM_INFINITY : k_rlim[1];
	FIX(rlim->rlim_cur);
	FIX(rlim->rlim_max);
#else
	uint64_t rlim_cur;
	uint64_t rlim_max;
	__wasi_errno_t error = __wasi_proc_rlimit_get(resource, &rlim_cur, &rlim_max);
	if (error != __WASI_ERRNO_SUCCESS) {
		errno = error;
		return -1;
	}
	rlim->rlim_cur = rlim_cur;
	rlim->rlim_max = rlim_max;
	FIX(rlim->rlim_cur);
	FIX(rlim->rlim_max);
#endif
	return 0;
}

weak_alias(getrlimit, getrlimit64);

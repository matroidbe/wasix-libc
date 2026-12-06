#include <setjmp.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
#ifdef __wasilibc_unmodified_upstream
#include "syscall.h"
#endif

hidden int __sigsetjmp_tail(sigjmp_buf jb, int ret)
{
#ifdef __wasilibc_unmodified_upstream
	void *p = jb->__ss;
	__syscall(SYS_rt_sigprocmask, SIG_SETMASK, ret?p:0, ret?0:p, _NSIG/8);
	return ret;
#else
	return EINVAL;
#endif
}

#if !defined(__wasilibc_unmodified_upstream) && defined(__wasm_exception_handling__)
int __wasilibc_sigsetjmp_save(sigjmp_buf jb, int savesigs)
{
	jb->__fl = savesigs ? 1 : 0;
	if (!savesigs) {
		return 0;
	}

	memset(jb->__ss, 0, sizeof jb->__ss);
	pthread_sigmask(SIG_SETMASK, NULL, (sigset_t *)jb->__ss);
	return 0;
}
#endif

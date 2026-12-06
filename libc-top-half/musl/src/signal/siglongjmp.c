#include <setjmp.h>
#include <signal.h>
#include <setjmp.h>
#ifdef __wasilibc_unmodified_upstream
#include "syscall.h"
#endif
#include "pthread_impl.h"

_Noreturn void siglongjmp(sigjmp_buf buf, int ret)
{
#if !defined(__wasilibc_unmodified_upstream) && defined(__wasm_exception_handling__)
	if (buf->__fl) {
		pthread_sigmask(SIG_SETMASK, (sigset_t *)buf->__ss, 0);
	}
#endif
	longjmp(buf, ret);
}

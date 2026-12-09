#include <sys/time.h>
#include <errno.h>
#ifdef __wasilibc_unmodified_upstream
#include "syscall.h"
#else
#include <wasi/api.h>
#endif

#define IS32BIT(x) !((x)+0x80000000ULL>>32)

int setitimer(int which, const struct itimerval *restrict new, struct itimerval *restrict old)
{
#ifdef __wasilibc_unmodified_upstream
	if (sizeof(time_t) > sizeof(long)) {
		time_t is = new->it_interval.tv_sec, vs = new->it_value.tv_sec;
		long ius = new->it_interval.tv_usec, vus = new->it_value.tv_usec;
		if (!IS32BIT(is) || !IS32BIT(vs))
			return __syscall_ret(-ENOTSUP);
		long old32[4];
		int r = __syscall(SYS_setitimer, which,
			((long[]){is, ius, vs, vus}), old32);
		if (!r && old) {
			old->it_interval.tv_sec = old32[0];
			old->it_interval.tv_usec = old32[1];
			old->it_value.tv_sec = old32[2];
			old->it_value.tv_usec = old32[3];
		}
		return __syscall_ret(r);
	}
	return syscall(SYS_setitimer, which, new, old);
#else
	/* it_value is when the timer first expires (zero disarms it); a non-zero
	 * it_interval makes it periodic. The runtime keeps one duration per
	 * signal, so a periodic timer repeats every it_value: callers that arm a
	 * one-shot timer (it_interval zero, as PostgreSQL's timeout.c does) get
	 * exactly what they asked for. Only ITIMER_REAL (SIGALRM) exists. */
	if (which != ITIMER_REAL) {
		errno = EINVAL;
		return -1;
	}
	if (new->it_value.tv_usec < 0 || new->it_value.tv_usec >= 1000000 ||
	    new->it_interval.tv_usec < 0 || new->it_interval.tv_usec >= 1000000 ||
	    new->it_value.tv_sec < 0 || new->it_interval.tv_sec < 0) {
		errno = EINVAL;
		return -1;
	}
	if (old) {
		/* The runtime cannot report the time left on the previous timer. */
		old->it_interval.tv_sec = 0;
		old->it_interval.tv_usec = 0;
		old->it_value.tv_sec = 0;
		old->it_value.tv_usec = 0;
	}
	__wasi_timestamp_t ts = ((__wasi_timestamp_t)new->it_value.tv_sec * 1000000000ULL)
		+ ((__wasi_timestamp_t)new->it_value.tv_usec * 1000ULL);
	__wasi_bool_t repeat = (new->it_interval.tv_sec || new->it_interval.tv_usec)
		? __WASI_BOOL_TRUE : __WASI_BOOL_FALSE;

	int ret = __wasi_proc_raise_interval((__wasi_signal_t)__WASI_SIGNAL_ALRM, ts, repeat);
	if (ret != 0) {
		errno = ret;
		return -1;
	}
	return 0;
#endif
}

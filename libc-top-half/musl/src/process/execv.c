#include <unistd.h>
#include <string.h>

#ifdef __wasilibc_unmodified_upstream
extern char **__environ;
#else
#include <stdlib.h>
#include <errno.h>
#include <wasi/api.h>
char *__wasilibc_exec_combine_strings(char *const strings[]);
#endif

int execv(const char *path, char *const argv[])
{
#ifdef __wasilibc_unmodified_upstream
	return execve(path, argv, __environ);
#else
	char *combined_argv = __wasilibc_exec_combine_strings(argv);
	if (combined_argv == NULL) {
		return -1;
	}

	int e = __wasi_proc_exec3(path, combined_argv, NULL, 0, NULL);
	/* A successful vfork+exec returns in the shared parent image immediately
	   before the restore longjmp. Release child marshaling storage first so
	   every backend launch returns the parent heap to its prior plateau. */
	free(combined_argv);
#ifdef __wasm_exception_handling__
	extern _Noreturn void __vfork_restore();
	if (e == 0) {
		__vfork_restore();
	}
#endif

	// Any ordinary return from proc_exec means it failed.
	errno = e;
	return -1;
#endif
}

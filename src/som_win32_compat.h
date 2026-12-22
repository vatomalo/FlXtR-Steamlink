#ifndef SOM_WIN32_COMPAT_H
#define SOM_WIN32_COMPAT_H
/* The few POSIX calls the SOM core makes, for the Windows (llvm-mingw, UCRT)
 * build of the standalone core. Included first; empty elsewhere. */
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <string.h>
#define mkdir(path,mode) ((void)(mode),_mkdir(path))
#ifndef PRIO_PROCESS
#define PRIO_PROCESS 0
#endif
/* Thread priority hint only (the worker threads ask for nice 19). */
static inline int som_win32_setpriority(int which,int who,int prio){(void)which;(void)who;(void)prio;return 0;}
#define setpriority som_win32_setpriority
static inline int som_win32_getpriority(int which,int who){(void)which;(void)who;return 0;}
#define getpriority som_win32_getpriority
typedef int id_t;
/* Flush to disk, symlinks (none followed or read here). */
#define fsync(fd) _commit(fd)
#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif
static inline long som_win32_readlink(const char *path,char *buf,size_t size){(void)path;(void)buf;(void)size;return -1;}
#define readlink som_win32_readlink
/* The performance report's process times: not measured on Windows. */
#include <time.h>
#include <sys/time.h>
#define RUSAGE_SELF 0
struct rusage {struct timeval ru_utime,ru_stime;long ru_minflt,ru_majflt,ru_nvcsw,ru_nivcsw,ru_maxrss;};
static inline int som_win32_getrusage(int who,struct rusage *u){(void)who;memset(u,0,sizeof(*u));return 0;}
#define getrusage som_win32_getrusage
#endif
#endif

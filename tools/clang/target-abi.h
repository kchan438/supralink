#ifndef SUPRALINK_TARGET_DECLARATIONS
#define SUPRALINK_TARGET_DECLARATIONS
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
typedef struct target_file FILE;
extern FILE _Stderr;
#define stderr (&_Stderr)
FILE *fopen(const char*,const char*);
size_t fread(void*,size_t,size_t,FILE*);
int fputs(const char*,FILE*),fclose(FILE*),fprintf(FILE*,const char*,...),vfprintf(FILE*,const char*,va_list),snprintf(char*,size_t,const char*,...),fputc(int,FILE*);
/* For iDriveDeck's MHD+ Suite workers (mhd_maps_worker.c, exhaust_flap_worker.c). */
extern FILE _Stdout;
#define stdout (&_Stdout)
int printf(const char*,...),puts(const char*);
/* For iDriveDeck's Bootmod3 Suite worker (bootmod3_suite_worker.c). */
int isalnum(int);
unsigned long strtoul(const char*,char**,int);
void exit(int);
void *memcpy(void*,const void*,size_t),*memset(void*,int,size_t),*memchr(const void*,int,size_t);
int memcmp(const void*,const void*,size_t),strcmp(const char*,const char*),isspace(int),isdigit(int);
char *strcpy(char*,const char*);
size_t strlen(const char*);
double strtod(const char*,char**);
unsigned long long strtoull(const char*,char**,int);
#define fabs __builtin_fabs
#define isfinite __builtin_isfinite
typedef int ssize_t;
typedef unsigned socklen_t;
struct sockaddr;
struct in_addr { uint32_t s_addr; };
struct sockaddr_in { uint8_t sin_len,sin_family; uint16_t sin_port; struct in_addr sin_addr; uint8_t sin_zero[8]; };
struct pollfd { int fd; short events,revents; };
enum {AF_INET=2,SOCK_STREAM=1,SOCK_DGRAM=2,MSG_PEEK=0x0002,IPPROTO_TCP=6,TCP_NODELAY=1,SOL_SOCKET=65535,SO_BROADCAST=0x20,SO_ERROR=0x1007,F_SETFL=4,O_NONBLOCK=128,POLLIN=5,POLLOUT=2};
#define htons __builtin_bswap16
int poll(struct pollfd*,unsigned,int),socket(int,int,int),connect(int,const struct sockaddr*,socklen_t),bind(int,const struct sockaddr*,socklen_t),fcntl(int,int,...),inet_pton(int,const char*,void*);
int setsockopt(int,int,int,const void*,socklen_t),getsockopt(int,int,int,void*,socklen_t*);
ssize_t recvfrom(int,void*,size_t,int,struct sockaddr*,socklen_t*);
ssize_t send(int,const void*,size_t,int),recv(int,void*,size_t,int),sendto(int,const void*,size_t,int,const struct sockaddr*,socklen_t);
int close(int),dup(int),getppid(void),setenv(const char*,const char*,int),open(const char*,int,...);
ssize_t read(int,void*,size_t),write(int,const void*,size_t);
unsigned alarm(unsigned);
int *__get_errno_ptr(void);
#define errno (*__get_errno_ptr())
enum {EINTR=4,EAGAIN=11,EWOULDBLOCK=11,ERANGE=34,EINPROGRESS=236,EADDRINUSE=248,ETIMEDOUT=260};
typedef int sig_atomic_t;
typedef struct {long words[2];} sigset_t;
typedef void (*handler_t)(int);
struct sigaction {handler_t sa_handler; int flags; sigset_t mask;};
#define SIG_DFL ((handler_t)0)
#define SIG_IGN ((handler_t)1)
enum {SIGHUP=1,SIGINT=2,SIGTERM=15,SIGPIPE=13,SIGALRM=14,SIG_BLOCK=0,SIG_UNBLOCK=1};
int sigaction(int,const struct sigaction*,struct sigaction*);
handler_t signal(int,handler_t);
int sigemptyset(sigset_t*),sigaddset(sigset_t*,int),sigprocmask(int,const sigset_t*,sigset_t*),pthread_sigmask(int,const sigset_t*,sigset_t*);
typedef int clockid_t;
struct timespec {unsigned tv_sec; long tv_nsec;};
enum {CLOCK_REALTIME=0,CLOCK_MONOTONIC=2};
int clock_gettime(clockid_t,struct timespec*);
/* For iDriveDeck's MG Flasher worker (mg_flasher_worker.c). */
#define EOF (-1)
char *fgets(char*,int,FILE*);
int fgetc(FILE*),ferror(FILE*);
size_t strspn(const char*,const char*);
typedef int pthread_t;
typedef struct {uint32_t words[2];} pthread_mutex_t,pthread_cond_t;
typedef struct {uint32_t words[8];} pthread_condattr_t;
int pthread_mutex_init(pthread_mutex_t*,const void*),pthread_mutex_lock(pthread_mutex_t*),pthread_mutex_unlock(pthread_mutex_t*);
int pthread_condattr_init(pthread_condattr_t*),pthread_condattr_destroy(pthread_condattr_t*),pthread_condattr_setclock(pthread_condattr_t*,clockid_t);
int pthread_cond_init(pthread_cond_t*,const pthread_condattr_t*),pthread_cond_broadcast(pthread_cond_t*),pthread_cond_timedwait(pthread_cond_t*,pthread_mutex_t*,const struct timespec*);
int pthread_create(pthread_t*,const void*,void*(*)(void*),void*),pthread_join(pthread_t,void**);
#define RTLD_NOW 2
#define RTLD_GLOBAL 256
void *dlopen(const char*,int),*dlsym(void*,const char*);
int dlclose(void*);
char *dlerror(void);
#endif

/* 起動の途中の失敗の真似。LD_PRELOAD で ECU に入れ、環境変数 FAIL_CALL（fork・socketpair・open）の、
 * FAIL_AT 回目の呼び出しだけを失敗させる。open は /dev/null を開く分だけを数える。ECU のコードは変えない */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define DECIMAL (10)
#define POINTER_LENGTH (sizeof(void *))

typedef pid_t (*ForkFunction)(void);
typedef int (*PairFunction)(int family, int type, int protocol, int *ends);
typedef int (*OpenFunction)(const char *path, int flags, ...);

static uint32_t ForkCount;
static uint32_t PairCount;
static uint32_t OpenCount;

static void Stop(void);
static uint32_t FindFailure(const char *name);
static bool FailsNull(const char *path);
static OpenFunction FindRealOpen(void);

/* 失敗させないまま、試験が合格になることを防ぐ */
static void Stop(void)
{
    perror("fail_start");
    abort();
}

/* name の、何回目を失敗させるか。失敗させないなら 0 */
static uint32_t FindFailure(const char *name)
{
    const char *call;
    const char *at;
    uint32_t number;
    int difference;
    bool isGiven;

    call = getenv("FAIL_CALL");
    at = getenv("FAIL_AT");
    number = 0U;
    difference = 0;
    isGiven = (call != NULL) && (at != NULL) && (name != NULL);
    if (isGiven == true)
    {
        number = (uint32_t)strtoul(at, NULL, DECIMAL);
        difference = strcmp(call, name);
    }
    else
    {
        Stop();
    }
    if (difference != 0)
    {
        number = 0U;
    }
    else
    {
        /* この関数を失敗させる */
    }
    return number;
}

pid_t fork(void)
{
    static ForkFunction real;
    static void *found;
    uint32_t failAt;
    pid_t result;

    failAt = FindFailure("fork");
    found = dlsym(RTLD_NEXT, "fork");
    result = -1;
    if (ForkCount < UINT32_MAX)
    {
        ForkCount++;
    }
    else
    {
        Stop();
    }
    if (found == NULL)
    {
        Stop();
    }
    else if (ForkCount == failAt)
    {
        errno = EAGAIN;
    }
    else
    {
        (void)memcpy(&real, &found, POINTER_LENGTH); /* 関数のポインターへは、直接は変えられない */
        result = real();
    }
    return result;
}

int socketpair(int family, int type, int protocol, int *ends)
{
    static PairFunction real;
    static void *found;
    uint32_t failAt;
    int result;
    bool isBroken;

    failAt = FindFailure("socketpair");
    found = dlsym(RTLD_NEXT, "socketpair");
    result = -1;
    if (PairCount < UINT32_MAX)
    {
        PairCount++;
    }
    else
    {
        Stop();
    }
    isBroken = (found == NULL) || (ends == NULL);
    if (isBroken == true)
    {
        Stop();
    }
    else if (PairCount == failAt)
    {
        errno = EMFILE;
    }
    else
    {
        (void)memcpy(&real, &found, POINTER_LENGTH); /* 同上 */
        result = real(family, type, protocol, ends);
    }
    return result;
}

/* 今の呼び出しを失敗させるか。/dev/null を開く分だけを数える */
static bool FailsNull(const char *path)
{
    uint32_t failAt;
    int difference;
    bool isNull;
    bool fails;

    failAt = FindFailure("open");
    difference = 1;
    if (path != NULL)
    {
        difference = strcmp(path, "/dev/null");
    }
    else
    {
        Stop();
    }
    isNull = (difference == 0);
    if (isNull == false)
    {
        /* ほかのファイル。数えない */
    }
    else if (OpenCount < UINT32_MAX)
    {
        OpenCount++;
    }
    else
    {
        Stop();
    }
    fails = (isNull == true) && (OpenCount == failAt);
    return fails;
}

/* 本物の open の場所。関数のポインターへは、直接は変えられないので、写して返す */
static OpenFunction FindRealOpen(void)
{
    static OpenFunction real;
    static void *found;

    found = dlsym(RTLD_NEXT, "open");
    if (found == NULL)
    {
        Stop();
    }
    else
    {
        (void)memcpy(&real, &found, POINTER_LENGTH);
    }
    return real;
}

int open(const char *path, int flags, ...)
{
    OpenFunction real;
    va_list arguments;
    unsigned int mode;
    uint32_t creates;
    int result;
    bool fails;

    creates = (uint32_t)flags & (uint32_t)O_CREAT;
    va_start(arguments, flags);
    if (creates != 0U)
    {
        mode = va_arg(arguments, unsigned int);
    }
    else
    {
        mode = 0U; /* 作らないときは、権限が渡されない */
    }
    va_end(arguments);
    real = FindRealOpen();
    result = -1;
    fails = FailsNull(path);
    if (path == NULL)
    {
        Stop();
    }
    else if (fails == true)
    {
        errno = ENFILE;
    }
    else
    {
        result = real(path, flags, mode);
    }
    return result;
}

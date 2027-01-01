/* 起動の途中の失敗の真似。LD_PRELOAD で ECU に入れ、環境変数 FAIL_CALL（fork・socketpair・open）の、
 * FAIL_AT 回目の呼び出しだけを失敗させる。open は /dev/null を開く分だけを数える。ECU のコードは変えない */
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <unistd.h>

#define TRUE ((uint8_t)1U)
#define FALSE ((uint8_t)0U)
#define DECIMAL (10)
#define POINTER_LENGTH (sizeof(void *))

typedef pid_t (*ForkFunction)(void);

static uint32_t ForkCount;
static uint32_t PairCount;
static uint32_t OpenCount;

static void Stop(void);
static uint32_t FindFailure(const char *name);
static uint8_t FailsNull(const char *path);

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
    uint8_t isGiven;

    call = getenv("FAIL_CALL");
    at = getenv("FAIL_AT");
    number = 0U;
    difference = 0;
    isGiven = (call != NULL) && (at != NULL) && (name != NULL);
    if (isGiven == TRUE)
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

/* 失敗させないときは、OS の「つながった口を2つ作る」を直接呼ぶ。C の部品の socketpair
 * も、中で同じものを呼んでいる */
int socketpair(int family, int type, int protocol, int *ends)
{
    uint32_t failAt;
    int result;

    failAt = FindFailure("socketpair");
    result = -1;
    if (PairCount < UINT32_MAX)
    {
        PairCount++;
    }
    else
    {
        Stop();
    }
    if (ends == NULL)
    {
        Stop();
    }
    else if (PairCount == failAt)
    {
        errno = EMFILE;
    }
    else
    {
        result = (int)syscall(SYS_socketpair, family, type, protocol, ends);
    }
    return result;
}

/* 今の呼び出しを失敗させるか。/dev/null を開く分だけを数える */
static uint8_t FailsNull(const char *path)
{
    uint32_t failAt;
    int difference;
    uint8_t isNull;
    uint8_t fails;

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
    if (isNull == FALSE)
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
    fails = (isNull == TRUE) && (OpenCount == failAt);
    return fails;
}

/* 失敗させないときは、OS の「ファイルを開く」を直接呼ぶ。C の部品の open も、中で同じものを呼んでいる */
int open(const char *path, int flags, ...)
{
    va_list arguments;
    unsigned int mode;
    uint32_t creates;
    int result;
    uint8_t fails;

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
    result = -1;
    fails = FailsNull(path);
    if (path == NULL)
    {
        Stop();
    }
    else if (fails == TRUE)
    {
        errno = ENFILE;
    }
    else
    {
        result = (int)syscall(SYS_openat, AT_FDCWD, path, flags, mode);
    }
    return result;
}

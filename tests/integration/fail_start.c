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
#define SAME (0) /* strcmp の、同じときの値 */
#define NO_BITS (0U)
#define TOOL_NAME ("fail_start")
#define ENV_CALL ("FAIL_CALL")
#define ENV_AT ("FAIL_AT")
#define CALL_FORK ("fork")
#define CALL_SOCKETPAIR ("socketpair")
#define CALL_OPEN ("open")
#define NULL_DEVICE ("/dev/null")

static void Stop(void);
static uint32_t FindFailure(const char *name);
static uint8_t FailsNull(const char *path);

static uint32_t ForkCount;
static uint32_t PairCount;
static uint32_t OpenCount;

/* 失敗させないまま、試験が合格になることを防ぐ */
static void Stop(void)
{
    perror(TOOL_NAME);
    abort();
}

/* name の、何回目を失敗させるか。失敗させないなら 0 */
static uint32_t FindFailure(const char *name)
{
    const char *call;
    const char *at;
    uint32_t number;
    int difference;

    call = getenv(ENV_CALL);
    at = getenv(ENV_AT);
    number = 0U;
    difference = 0;
    if ((call != NULL) && (at != NULL) && (name != NULL))
    {
        number = (uint32_t)strtoul(at, NULL, DECIMAL);
        difference = strcmp(call, name);
    }
    else
    {
        Stop();
    }
    if (difference != SAME)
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
    static pid_t (*real)(void);
    static void *found;
    uint32_t failAt;
    size_t size;
    pid_t result;

    failAt = FindFailure(CALL_FORK);
    found = dlsym(RTLD_NEXT, CALL_FORK);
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
        size = sizeof(found);
        (void)memcpy(&real, &found, size); /* 関数のポインターへは、直接は変えられない */
        result = real();
    }
    real = NULL;
    found = NULL;
    return result;
}

/* 失敗させないときは、OS の「つながった口を2つ作る」を直接呼ぶ。C の部品の socketpair
 * も、中で同じものを呼んでいる */
int socketpair(int family, int type, int protocol, int *ends)
{
    uint32_t failAt;
    int result;

    failAt = FindFailure(CALL_SOCKETPAIR);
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
    uint8_t fails;

    failAt = FindFailure(CALL_OPEN);
    difference = 1;
    if (path != NULL)
    {
        difference = strcmp(path, NULL_DEVICE);
    }
    else
    {
        Stop();
    }
    if (difference != SAME)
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
    if ((difference == SAME) && (OpenCount == failAt))
    {
        fails = TRUE;
    }
    else
    {
        fails = FALSE;
    }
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
    if (creates != NO_BITS)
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

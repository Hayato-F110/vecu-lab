/* 起動の途中の失敗の真似。LD_PRELOAD で ECU に入れ、環境変数 FAIL_CALL（fork か socketpair）の、
 * FAIL_AT 回目の呼び出しだけを失敗させる。ECU のコードは変えない */
#include <dlfcn.h>
#include <errno.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define DECIMAL (10)

typedef pid_t (*ForkFunction)(void);
typedef int (*PairFunction)(int family, int type, int protocol, int *ends);

static uint32_t ForkCount;
static uint32_t PairCount;

static bool Fails(const char *name, uint32_t count);
static void *Find(const char *name);

static bool Fails(const char *name, uint32_t count)
{
    const char *call;
    const char *at;
    uint32_t number;
    int difference;
    bool result;

    call = getenv("FAIL_CALL");
    at = getenv("FAIL_AT");
    result = false;
    if ((call == NULL) || (at == NULL) || (name == NULL))
    {
        abort(); /* 失敗させないまま、試験が合格になることを防ぐ */
    }
    else
    {
        difference = strcmp(call, name);
        number = (uint32_t)strtoul(at, NULL, DECIMAL);
        result = (difference == 0) && (count == number);
    }
    return result;
}

/* 本物の関数。なければ止まる */
static void *Find(const char *name)
{
    void *found;

    found = dlsym(RTLD_NEXT, name);
    if (found == NULL)
    {
        perror("dlsym");
        abort();
    }
    else
    {
        /* 見つかった */
    }
    return found;
}

pid_t fork(void)
{
    static ForkFunction real;
    void *found;
    pid_t result;
    bool fails;

    ForkCount++;
    fails = Fails("fork", ForkCount);
    if (fails == true)
    {
        errno = EAGAIN;
        result = -1;
    }
    else
    {
        found = Find("fork");
        (void)memcpy(&real, &found, sizeof(real)); /* 関数のポインターへは、直接は変えられない */
        result = real();
    }
    return result;
}

int socketpair(int family, int type, int protocol, int *ends)
{
    static PairFunction real;
    void *found;
    int result;
    bool fails;

    PairCount++;
    fails = Fails("socketpair", PairCount);
    if (fails == true)
    {
        errno = EMFILE;
        result = -1;
    }
    else
    {
        found = Find("socketpair");
        (void)memcpy(&real, &found, sizeof(real)); /* 同上 */
        result = real(family, type, protocol, ends);
    }
    return result;
}

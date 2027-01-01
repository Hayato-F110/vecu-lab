/* 遅い記憶装置の真似。LD_PRELOAD で ECU に入れ、fsync だけを遅くする。ECU のコードは変えない。
 * 遅さ（ms）は、環境変数 SLOW_FSYNC_FILE が指すファイルから毎回読むので、試験の途中で変えられる */
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define TEXT_LENGTH (16U) /* 遅さの数字（ms）が入る長さ */
#define DECIMAL (10)
#define MS_PER_S (1000U)
#define NS_PER_MS (1000000U)
#define MAX_SECONDS (3600U) /* 遅さの上限。試験で使う値は、これよりずっと短い */
#define MAX_TRIES (1000U)   /* 合図で中断されたときに、残りを待ち直す回数の上限 */
#define TEXT_SLOW_FSYNC_FILE ("SLOW_FSYNC_FILE")
#define NO_BYTES (0)
#define SLEPT_ALL (0) /* nanosleep の、最後まで待ったときの値 */

static void Stop(void);
static uint32_t ReadDelay(void);
static struct timespec ToTime(uint32_t milliseconds);

static const struct timespec NoTime = {.tv_sec = 0};

/* 遅くならないまま、試験が合格になることを防ぐ */
static void Stop(void)
{
    perror(TEXT_SLOW_FSYNC_FILE);
    abort();
}

static uint32_t ReadDelay(void)
{
    static char text[TEXT_LENGTH];
    const char *path;
    size_t room; /* 文字の終わりの印を除いた長さ */
    int flags;
    int file;
    ssize_t length;
    uint32_t milliseconds;

    explicit_bzero(text, TEXT_LENGTH);
    length = -1;
    path = getenv(TEXT_SLOW_FSYNC_FILE);
    if (path != NULL)
    {
        flags = O_RDONLY | O_CLOEXEC;
        file = open(path, flags);
        room = TEXT_LENGTH - 1U;
        length = read(file, text, room); /* 開けていなければ、読むのも失敗する */
        (void)close(file);               /* 読むだけなので、失う内容はない */
    }
    else
    {
        /* 下で止まる */
    }
    if (length <= NO_BYTES)
    {
        Stop();
    }
    else
    {
        /* 読めた */
    }
    milliseconds = (uint32_t)strtoul(text, NULL, DECIMAL);
    explicit_bzero(text, TEXT_LENGTH);
    return milliseconds;
}

static struct timespec ToTime(uint32_t milliseconds)
{
    struct timespec time;
    uint32_t used;
    uint32_t next;
    uint32_t seconds;

    time.tv_sec = 0;
    used = 0U;
    for (seconds = 0U; seconds < MAX_SECONDS; seconds++)
    {
        next = used + MS_PER_S;
        if (next <= milliseconds)
        {
            used = next;
            time.tv_sec = (time_t)(seconds + 1U);
        }
        else
        {
            /* 残りは1秒より短い */
        }
    }
    time.tv_nsec = (int64_t)(milliseconds - used) * NS_PER_MS;
    return time;
}

int fsync(int file)
{
    static struct timespec rest;
    uint32_t milliseconds;
    uint32_t tries;
    int slept;
    int result;

    milliseconds = ReadDelay();
    rest = ToTime(milliseconds);
    slept = -1;
    for (tries = 0U; tries < MAX_TRIES; tries++)
    {
        if (slept != SLEPT_ALL)
        {
            slept = nanosleep(&rest, &rest); /* 合図で中断されたら、残りを待つ */
        }
        else
        {
            /* 待ち終わった */
        }
    }
    result = (int)syscall(SYS_fsync, file);
    rest = NoTime;
    return result;
}

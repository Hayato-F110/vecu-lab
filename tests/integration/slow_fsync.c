/* 遅い記憶装置の真似。LD_PRELOAD で ECU に入れ、fsync だけを遅くする。ECU のコードは変えない。
 * 遅さ（ms）は、環境変数 SLOW_FSYNC_FILE が指すファイルから毎回読むので、試験の途中で変えられる */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define TEXT_LENGTH (16) /* 遅さの数字（ms）が入る長さ */
#define DECIMAL (10)
#define MS_PER_S (1000)
#define NS_PER_MS (1000000L)

static long Milliseconds(void)
{
    char text[TEXT_LENGTH] = {0};
    const char *const path = getenv("SLOW_FSYNC_FILE");
    const int file = (path != NULL) ? open(path, O_RDONLY | O_CLOEXEC) : -1;

    if (file >= 0)
    {
        if (read(file, text, sizeof(text) - 1U) <= 0)
        {
            /* 遅くならないまま、試験が合格になることを防ぐ */
            perror(path);
            abort();
        }
        else
        {
            /* 読めた */
        }
        (void)close(file); /* 読むだけなので、失う内容はない */
    }
    return strtol(text, NULL, DECIMAL);
}

int fsync(int file)
{
    const long ms = Milliseconds();
    struct timespec rest = {ms / MS_PER_S, (ms % MS_PER_S) * NS_PER_MS};

    while (nanosleep(&rest, &rest) != 0)
    {
        /* 合図で中断されたら、残りを待つ */
    }
    return (int)syscall(SYS_fsync, file);
}

/* 遅い記憶装置の真似。LD_PRELOAD で ECU に入れ、fsync だけを遅くする。ECU のコードは変えない。
 * 遅さ（ms）は、環境変数 SLOW_FSYNC_FILE が指すファイルから毎回読むので、試験の途中で変えられる */
#include <fcntl.h>
#include <stdlib.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

static long Milliseconds(void)
{
    char text[16] = {0};
    const char *const path = getenv("SLOW_FSYNC_FILE");
    const int file = (path != NULL) ? open(path, O_RDONLY | O_CLOEXEC) : -1;

    if (file >= 0)
    {
        (void)!read(file, text, sizeof(text) - 1U);
        (void)close(file);
    }
    return strtol(text, NULL, 10);
}

int fsync(int file)
{
    const long ms = Milliseconds();
    struct timespec rest = {ms / 1000, (ms % 1000) * 1000000L};

    while (nanosleep(&rest, &rest) != 0)
    {
        /* 合図で中断されたら、残りを待つ */
    }
    return (int)syscall(SYS_fsync, file);
}

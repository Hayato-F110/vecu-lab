/* PC の上の出力（標準出力）。試験が読むもので、書けなくても、読まれなくても、錠の動きを変えない（SWR-044）。
 * 出力の行：ready / io <名前> <値> <tick> / event <出来事> <対象> <tick> / done <tick>
 */
#include "EcuM_Output.h"

#include <stddef.h>
#include <stdio.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "Dem.h"
#include "IoHwAb.h"
#include "Os.h"

/* 1行の長さ。4096 バイト（Linux の PIPE_BUF）以下なら、
 * パイプには全部書けるか、1文字も書かれないかのどちらか */
#define LINE_LENGTH (128U)

static char Line[LINE_LENGTH];

static void WriteLine(int length);

/* Line を1回で書く。printf はためてから書くので、書けなかった分があとの行に混ざる */
static void WriteLine(int length)
{
    ssize_t written;
    bool fits;

    fits = (length > 0) && ((size_t)length < LINE_LENGTH);
    if (fits == true)
    {
        written = write(STDOUT_FILENO, Line, (size_t)length);
        (void)written; /* 書けない行は捨てる。待つと、施錠と CAN の処理が止まる */
    }
    else
    {
        /* 行に収まらない。途中で切れた行は書かない */
    }
}

/* 待たない設定はパイプだけ。端末では、標準入力も同じ設定になり、入力を待てなくなる */
Std_ReturnType EcuMOutput_Init(void)
{
    static struct stat output;
    Std_ReturnType result;
    int flags;
    int error;
    bool isPipe;
    bool failed;

    result = E_OK;
    error = fstat(STDOUT_FILENO, &output);
    isPipe = (error == 0) && S_ISFIFO(output.st_mode);
    if (isPipe == true)
    {
        flags = fcntl(STDOUT_FILENO, F_GETFL);
        failed = (flags < 0);
        flags = flags | O_NONBLOCK;
        error = fcntl(STDOUT_FILENO, F_SETFL, flags);
        failed = failed || (error < 0);
        if (failed == true)
        {
            result = E_NOT_OK;
        }
        else
        {
            /* 書けないときは、待たずに失敗が返る */
        }
    }
    else
    {
        /* ファイルか端末か、開いていない。そのまま使う */
    }
    return result;
}

void EcuMOutput_Ready(void)
{
    int length;

    length = snprintf(Line, LINE_LENGTH, "ready\n");
    WriteLine(length);
}

void EcuMOutput_Done(uint32_t tick)
{
    int length;

    length = snprintf(Line, LINE_LENGTH, "done %lu\n", (unsigned long)tick);
    WriteLine(length);
}

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result;
    uint32_t tick;
    int length;

    result = E_NOT_OK;
    if (ioIndex < Bsw_Ecu.ioCount)
    {
        tick = Os_GetTick();
        length = snprintf(Line, LINE_LENGTH, "io %s %u %lu\n", Bsw_IoNames[ioIndex], (unsigned int)value,
                          (unsigned long)tick);
        WriteLine(length);
        result = E_OK;
    }
    else
    {
        /* 表にない番号。書き出さない */
    }
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    uint32_t tick;
    int length;
    bool ready;

    ready = (event != NULL) && (source != NULL);
    if (ready == true)
    {
        tick = Os_GetTick();
        length = snprintf(Line, LINE_LENGTH, "event %s %s %lu\n", event, source, (unsigned long)tick);
        WriteLine(length);
    }
    else
    {
        /* 書くものがない */
    }
}

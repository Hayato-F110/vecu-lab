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

static size_t WriteOnce(size_t sent, size_t end);
static void WriteLine(size_t length);
static bool StopWaiting(void);

/* Line の、sent から end の前までを1回書き、書けた文字の数を返す。書けなければ 0 */
static size_t WriteOnce(size_t sent, size_t end)
{
    ssize_t written;
    size_t left;
    size_t advanced;

    advanced = 0U;
    left = end - sent;
    written = write(STDOUT_FILENO, &Line[sent], left);
    if (written > 0)
    {
        advanced = (size_t)written;
    }
    else
    {
        /* 書けない */
    }
    return advanced;
}

/* Line を書く。printf はためてから書くので、書けなかった分があとの行に混ざる。
 * パイプは1回で全部書ける。端末は、途中で合図が来ると書けた分だけで戻るので、残りを書く。
 * 行を作れなかったとき（snprintf が負の数を返したとき）は、とても大きい長さになり、書かない */
static void WriteLine(size_t length)
{
    size_t sent;
    size_t end;
    uint32_t i;

    sent = 0U;
    end = 0U;
    if (length < LINE_LENGTH)
    {
        end = length;
    }
    else
    {
        /* 行に収まらない。途中で切れた行は書かない */
    }
    for (i = 0U; i < LINE_LENGTH; i++) /* 1回に1文字以上進むので、行の長さの回数で足りる */
    {
        if (sent < end)
        {
            size_t advanced;

            advanced = WriteOnce(sent, end);
            sent += advanced;
            if (advanced == 0U)
            {
                end = 0U; /* 書けない残りは捨てる。待つと、施錠と CAN の処理が止まる */
            }
            else
            {
                /* 残りがあれば、次の回で書く */
            }
        }
        else
        {
            /* 書き終えたか、あきらめた */
        }
    }
}

/* 標準出力を、書けないときは待たずに失敗を返す設定にする */
static bool StopWaiting(void)
{
    uint32_t flags;
    int current;
    int error;
    bool ok;

    current = fcntl(STDOUT_FILENO, F_GETFL);
    ok = (current >= 0);
    if (ok == true)
    {
        flags = (uint32_t)current | (uint32_t)O_NONBLOCK;
        error = fcntl(STDOUT_FILENO, F_SETFL, (int)flags);
        ok = (error >= 0);
    }
    else
    {
        /* 今の設定を読めない。設定も変えない */
    }
    return ok;
}

/* 待たない設定はパイプだけ。端末では、標準入力も同じ設定になり、入力を待てなくなる */
Std_ReturnType EcuMOutput_Init(void)
{
    static struct stat output;
    Std_ReturnType result;
    int error;
    bool isPipe;
    bool ready;

    result = E_NOT_OK;
    error = fstat(STDOUT_FILENO, &output);
    isPipe = (error == 0) && S_ISFIFO(output.st_mode);
    ready = true;
    if (isPipe == true)
    {
        ready = StopWaiting();
    }
    else
    {
        /* ファイルか端末か、開いていない。そのまま使う */
    }
    if (ready == true)
    {
        result = E_OK;
    }
    else
    {
        /* 読まれない出力に待たされうる。起動しない */
    }
    return result;
}

void EcuMOutput_MainFunction(void)
{
}

void EcuMOutput_Ready(void)
{
    int length;

    length = snprintf(Line, LINE_LENGTH, "ready\n");
    WriteLine((size_t)length);
}

void EcuMOutput_Done(uint32_t tick)
{
    int length;

    length = snprintf(Line, LINE_LENGTH, "done %lu\n", (unsigned long)tick);
    WriteLine((size_t)length);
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
        WriteLine((size_t)length);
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
        WriteLine((size_t)length);
    }
    else
    {
        /* 書くものがない */
    }
}

/* 小さな周期スケジューラ。1 tick ごとに呼ばれ、周期の来た Runnable を表の順に動かす。
 * 時計は、だれが進めるかを EcuM が決めるので、試験で10秒を待たずに進められる。
 * Runnable の動かし方（Os_RunTask）と始め方（Os_Start）だけが、OS の版ごとに違う：
 *   自作の版 bsw/os/OsOwn.c、FreeRTOS の版 bsw/os_freertos/OsFreeRtos.c */
#include "Os.h"

#include "Bsw_Cfg.h"
#include "Os_Port.h"

static uint32_t Tick;
/* 前に動かしてからの周期の数 */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static uint32_t Elapsed[OS_MAX_TASKS];

uint32_t Os_GetTick(void)
{
    return Tick;
}

void Os_AdvanceTick(void)
{
    /* 一周して 0 に戻る（10 ms の周期で約497日）。経過を見る側は、差で見て、一周より長く残る値を片付ける。
     * Runnable の間隔は、別に数えるので変わらない */
    if (Tick < UINT32_MAX)
    {
        Tick++;
    }
    else
    {
        Tick = 0U;
    }
}

void Os_SkipTicks(uint32_t count)
{
    uint32_t left; /* いちばん大きい番号までの残り */

    left = UINT32_MAX - Tick;
    if (count <= left)
    {
        Tick = Tick + count;
    }
    else
    {
        Tick = count - left - 1U; /* いちばん大きい番号の次は 0 */
    }
}

void Os_RunTick(void)
{
    uint8_t i;
    uint32_t next;

    for (i = 0U; i < Bsw_Ecu.taskCount; i++)
    {
        next = Elapsed[i] + 1U;
        if (next < Os_Tasks[i].periodTicks)
        {
            Elapsed[i] = next; /* この Runnable の周期ではない */
        }
        else
        {
            Elapsed[i] = 0U;
            Os_RunTask(i);
        }
    }
}

/* 小さな周期スケジューラ。1 tick ごとに呼ばれ、周期の来た Runnable を表の順に動かす。
 * 時計は、だれが進めるかを EcuM が決めるので、試験で10秒を待たずに進められる。
 * Runnable の動かし方（Os_RunTask）と始め方（Os_Start）だけが、OS の版ごとに違う：
 *   自作の版 bsw/os/OsOwn.c、FreeRTOS の版 bsw/os_freertos/OsFreeRtos.c */
#include "Os_Port.h"

static uint32_t Tick = 0U;

uint32_t Os_GetTick(void)
{
    return Tick;
}

void Os_AdvanceTick(void)
{
    Tick++; /* 一周して 0 に戻ってよい。使う側は、差だけを見る */
}

void Os_RunTick(void)
{
    for (uint8_t i = 0U; i < Os_TaskCount; i++)
    {
        if ((Tick % Os_Tasks[i].periodTicks) == 0U)
        {
            Os_RunTask(i);
        }
        else
        {
            /* この Runnable の周期ではない */
        }
    }
}

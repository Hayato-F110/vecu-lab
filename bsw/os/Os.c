/* 小さな周期スケジューラ。1 tick ごとに呼ばれ、周期の来た Runnable を表の順に動かす。
 * 時計は持たない（だれが tick を進めるかは EcuM が決める）ので、試験で10秒を待たずに進められる。 */
#include "Bsw.h"

static uint32_t Tick = 0U;

uint32_t Os_GetTick(void)
{
    return Tick;
}

void Os_AdvanceTick(void)
{
    Tick++;
}

void Os_RunTick(void)
{
    for (uint8_t i = 0U; i < Os_TaskCount; i++)
    {
        if ((Tick % Os_Tasks[i].periodTicks) == 0U)
        {
            Os_Tasks[i].entry();
        }
    }
}

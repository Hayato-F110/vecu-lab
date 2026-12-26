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
    /* 一周して 0 に戻る（10 ms の周期で約497日）。経過を見る側は、差で見て、一周より長く残る値を片付ける
     * （例外は、保存を待つフレーム。docs/standard/06-safety-and-security.md の「残るリスク」）。
     * Os_RunTick の周期の判定は、一周する所で1回だけ、間隔が短くなることがある（1周期より短くなるだけ）。
     * 早く動くだけで、止まらず、続きもしないので、周期を数える変数を増やさずに受け入れる */
    Tick++;
}

void Os_RunTick(void)
{
    for (uint8_t i = 0U; i < Bsw_Ecu.taskCount; i++)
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

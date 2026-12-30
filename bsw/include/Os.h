/* OS の層：時計と、周期の処理（Runnable）を動かす順番 */
#ifndef OS_H
#define OS_H

#include "Std_Types.h"

#define OS_MAX_TASKS (8U)

typedef struct
{
    void (*entry)(void);
    uint32_t periodTicks;
} Os_TaskConfig;

uint32_t Os_GetTick(void);
void Os_AdvanceTick(void); /* 周期の最初に1回。受信もタイマーも SWC も、同じ時刻を見る */
void Os_RunTick(void);

/* body を、OS を始めた状態で1回動かし、終わったら E_OK で戻る。始められなければ、動かさずに E_NOT_OK */
Std_ReturnType Os_Start(void (*body)(void));

extern const Os_TaskConfig Os_Tasks[];

#endif

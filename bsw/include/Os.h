/* OS の層：時計と、周期の処理（Runnable）を動かす順番 */
#ifndef OS_H
#define OS_H

#include "Std_Types.h"

#define OS_MAX_TASKS (8U)

typedef struct
{
    uint32_t periodTicks;
} Os_TaskConfig;

uint32_t Os_GetTick(void);
void Os_AdvanceTick(void);         /* 周期の最初に1回。受信もタイマーも SWC も、同じ時刻を見る */
void Os_SkipTicks(uint32_t count); /* 番号だけを進める。Runnable は動かさない（SWR-049） */
void Os_RunTick(void);

/* Os_MainBody を、OS を始めた状態で1回動かし、終わったら E_OK で戻る。始められなければ、動かさずに E_NOT_OK
 */
Std_ReturnType Os_Start(void);

/* OS の層が呼ぶ処理。中身は、ほかの部品が書く。関数の番地を渡さず、決まった名前で呼ぶ */
void Os_MainBody(void);          /* ECU の本体。EcuM.c */
void Os_CallTask(uint8_t index); /* Os_Tasks の番号の Runnable を1回動かす。生成した Bsw_Cfg.c */

extern const Os_TaskConfig Os_Tasks[];

#endif

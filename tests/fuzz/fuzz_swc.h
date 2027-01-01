/* ファジングで使う、SWC の代役。本物の SWC は、状態を最初に戻す口がないので使わない */
#ifndef FUZZ_SWC_H
#define FUZZ_SWC_H

#include "Std_Types.h"

#define MOVING_SPEED (5U) /* km/h。これ以上は走行中（SWR-043）。代役と、照らし合わせの両方が使う */

typedef struct
{
    uint8_t motion; /* BSW に知らせた車の状態 */
    uint8_t unlocked;
    uint8_t denied;
    uint8_t spare; /* 大きさを4の倍数にそろえる */
} SwcResult;

/* 生成した RTE の、本物の関数 */
void Real_Rte_OnMessageLost(uint8_t messageIndex);
void Real_Rte_OnMessageArrived(uint8_t messageIndex);
void Swc_Reset(void);
SwcResult Swc_Step(void);

#endif

/* ファジングで使う、SWC の代役（DTE-48）。本物の SWC は、状態を最初に戻す口がないので使わない */
#ifndef FUZZ_SWC_H
#define FUZZ_SWC_H

#include "Bsw.h"

typedef struct
{
    uint8_t motion; /* BSW に知らせた車の状態 */
    bool unlocked;
    bool denied;
} SwcResult;

void Real_Rte_OnMessageLost(uint8_t messageIndex); /* 生成した RTE の、本物の関数 */
void Swc_Reset(void);
SwcResult Swc_Step(void);

#endif

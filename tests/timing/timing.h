/* 処理時間を測る道具の、共通の部分（timing.c）と、カウンターの保存の分（timing_save.c）の約束 */
#ifndef TIMING_H
#define TIMING_H

#include "Std_Types.h"

typedef enum
{
    PROBE_EMPTY = 0, /* 何もしない。測ること自体の時間 */
    PROBE_CYCLE,
    PROBE_RECEIVE,
    PROBE_FRAME,
    PROBE_DELIVER,
    PROBE_CHALLENGE,
    PROBE_DECRYPT,
    PROBE_ENCRYPT,
    PROBE_WRITE_KEY,
    PROBE_SAVE_COUNTER,
    PROBE_RUNNABLE /* いちばん後ろ。これに Runnable の番号を足す */
} ProbeId;

uint64_t Timing_ReadNow(void);
/* start から今までを、1回分として記録する */
void Timing_Finish(uint32_t probe, uint64_t start, uint8_t worked);

#endif

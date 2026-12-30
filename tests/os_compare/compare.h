/* 自作の版と FreeRTOS の版を比べる道具の、共通の部分（compare.c）と、版ごとの部分の約束 */
#ifndef COMPARE_H
#define COMPARE_H

#include "Std_Types.h"

#define PERIOD_US (10000U)
#define LONG_EVERY (20U)
#define LONG_US (50000U)
#define ADDITIONS (100U)
#define ADDITIONS_BOTH (200U)
#define SLOW_ADD_US (3000U) /* 「読む・待つ・書く」の待つ時間 */

_Static_assert(ADDITIONS_BOTH == (ADDITIONS + ADDITIONS), "ADDITIONS_BOTH の値");

uint64_t Compare_NowUs(void);
/* CPU を使い続ける。眠ると、ほかの処理に譲ってしまう */
void Compare_Work(uint64_t us);
/* 10 ms の処理。始めた時刻だけを記録する */
void Compare_StartShort(void);
void Compare_Short(void);
uint8_t Compare_IsDone(void);
void Compare_Report(const char *name);
void Compare_ReportSum(const char *name, uint32_t sum);

/* 版ごとの部分（compare_own.c か compare_freertos.c のどちらか）。全部の測定をする */
void Compare_RunAll(void);

#endif

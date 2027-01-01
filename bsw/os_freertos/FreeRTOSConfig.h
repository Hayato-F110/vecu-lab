/* FreeRTOS の設定。名前は FreeRTOS が決めたもの */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include <assert.h>

#define configASSERT(x) (assert(x)) /* 決まりに反する使い方なら、止まる */

/* 優先度の高いタスクが、すぐに割り込む。同じ優先度を時間で切り替えることはしない */
#define configUSE_PREEMPTION (1)
#define configUSE_TIME_SLICING (0)
#define configMAX_PRIORITIES (4)
#define configTICK_RATE_HZ (1000)
#define configTICK_TYPE_WIDTH_IN_BITS (2) /* 64ビット。test_os_clock.c が、大きさを確かめる */

/* メモリーは、すべて始めから取っておく。動かしている間に足りなくなることがない */
#define configSUPPORT_STATIC_ALLOCATION (1)
#define configSUPPORT_DYNAMIC_ALLOCATION (0)
#define configKERNEL_PROVIDED_STATIC_MEMORY (1)
#define configMINIMAL_STACK_SIZE (4096)

#define configMAX_TASK_NAME_LEN (16)
#define configUSE_IDLE_HOOK (0)
#define configUSE_TICK_HOOK (0)
#define configCHECK_FOR_STACK_OVERFLOW (0) /* Linux 版は、スタックを pthread が持つので使えない */

/* 使う機能。排他（mutex）は、違いを測るプログラム（tests/os_compare）だけが使う */
#define configUSE_TASK_NOTIFICATIONS (1)
#define configUSE_MUTEXES (1)
#define INCLUDE_vTaskDelayUntil (1)
#define INCLUDE_vTaskDelay (1)
#define INCLUDE_vTaskSuspend (1)
#define INCLUDE_xTaskGetCurrentTaskHandle (1)

#endif

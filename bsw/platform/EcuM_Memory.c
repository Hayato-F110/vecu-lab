/* 鍵を持っている間、メモリーの中を見せない設定（SWR-047）。
 * 記録の大きさを 0 にする方法は、記録を別のプログラムに渡す PC では効かないので、使わない */
#include "EcuM_Memory.h"

#include <sys/prctl.h>

#include "Posix.h"

#define HIDDEN (0UL) /* PR_SET_DUMPABLE の値 */
#define VISIBLE (1UL)
#define NOT_USED (0UL) /* prctl の、使わない引数 */

static uint8_t SetVisibility(unsigned long visibility);

static uint8_t SetVisibility(unsigned long visibility)
{
    int error;
    uint8_t ok;

    error = prctl(PR_SET_DUMPABLE, visibility, NOT_USED, NOT_USED, NOT_USED);
    if (error == POSIX_OK)
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    return ok;
}

uint8_t EcuMMemory_Hide(void)
{
    uint8_t ok;

    ok = SetVisibility(HIDDEN);
    return ok;
}

void EcuMMemory_Show(void)
{
    (void)SetVisibility(VISIBLE); /* 戻せなくても、このあと終わるだけ */
}

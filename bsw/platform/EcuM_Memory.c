/* 鍵を持っている間、メモリーの中を見せない設定（SWR-047）。
 * 記録の大きさを 0 にする方法は、記録を別のプログラムに渡す PC では効かないので、使わない */
#include "EcuM_Memory.h"

#include <sys/prctl.h>

#define HIDDEN (0UL) /* PR_SET_DUMPABLE の値 */
#define VISIBLE (1UL)

static bool SetVisibility(unsigned long visibility);

static bool SetVisibility(unsigned long visibility)
{
    int error;
    bool ok;

    error = prctl(PR_SET_DUMPABLE, visibility, 0UL, 0UL, 0UL);
    ok = (error == 0);
    return ok;
}

bool EcuMMemory_Hide(void)
{
    bool ok;

    ok = SetVisibility(HIDDEN);
    return ok;
}

void EcuMMemory_Show(void)
{
    (void)SetVisibility(VISIBLE); /* 戻せなくても、このあと終わるだけ */
}

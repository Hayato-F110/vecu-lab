/* SWC の代役：ecu_a。車の状態は、入力の操作で決める */
#include "BswM.h"
#include "fuzz_swc.h"

void Swc_Reset(void)
{
}

SwcResult Swc_Step(void)
{
    const SwcResult result = {.motion = BSWM_MOTION_UNKNOWN};

    return result;
}

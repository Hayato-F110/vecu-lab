/* SWC が知らせた車の状態を持つ（SWR-036）。AUTOSAR の BswM に当たる。
 * 本物は、決まりを評価して動作を起こす。ここは最後の値を持ち、KeyM が聞くだけ */
#include "BswM.h"

static uint8_t CurrentMotion; /* 起動のときに BswM_Init が決める */

void BswM_Init(void)
{
    CurrentMotion = BSWM_MOTION_UNKNOWN;
}

void BswM_SetVehicleMotion(uint8_t motion)
{
    bool known;

    known = (motion == BSWM_MOTION_MOVING) || (motion == BSWM_MOTION_STOPPED);
    if (known == true)
    {
        CurrentMotion = motion;
    }
    else
    {
        CurrentMotion = BSWM_MOTION_UNKNOWN; /* 決まりにない値で、前の「停車中」を残さない */
    }
}

uint8_t BswM_GetVehicleMotion(void)
{
    return CurrentMotion;
}

/* SWC の代役：ecu_b。毎周期、車速を読んで車の状態を知らせ、停車中のときだけ解錠する（SWR-036・043） */
#include "BswM.h"
#include "Bsw_Cfg.h"
#include "Rte.h"
#include "fuzz_swc.h"

/* 起動の直後：車速は「分からない」、届いた要求はない */
void Swc_Reset(void)
{
    static KeyRequest_t request;
    uint8_t i;

    request = KEYREQUEST_NONE;
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        Real_Rte_OnMessageLost(i);
    }
    (void)Rte_Receive_SmartUnlock_UnlockRequest(&request); /* 残った要求を捨てる */
}

SwcResult Swc_Step(void)
{
    static VehicleSpeed_t speed;
    static KeyRequest_t request;
    SwcResult result;
    Std_ReturnType received;
    uint8_t requested;

    speed = VEHICLESPEED_UNKNOWN;
    request = KEYREQUEST_NONE;
    result.motion = BSWM_MOTION_STOPPED;
    result.spare = 0U;
    (void)Rte_Read_SmartUnlock_VehicleSpeed(&speed); /* 読めないときは UNKNOWN のまま */
    if (speed == VEHICLESPEED_UNKNOWN)
    {
        result.motion = BSWM_MOTION_UNKNOWN;
    }
    else if (speed >= MOVING_SPEED)
    {
        result.motion = BSWM_MOTION_MOVING;
    }
    else
    {
        /* 停車中 */
    }
    (void)Rte_Write_SmartUnlock_VehicleMotion(result.motion); /* 決まった値だけを渡す */
    received = Rte_Receive_SmartUnlock_UnlockRequest(&request);
    if ((received == E_OK) && (request == KEYREQUEST_UNLOCK))
    {
        requested = TRUE;
    }
    else
    {
        requested = FALSE;
    }
    if ((requested == TRUE) && (result.motion == BSWM_MOTION_STOPPED))
    {
        result.unlocked = TRUE;
    }
    else
    {
        result.unlocked = FALSE;
    }
    if ((requested == TRUE) && (result.motion != BSWM_MOTION_STOPPED))
    {
        result.denied = TRUE;
    }
    else
    {
        result.denied = FALSE;
    }
    return result;
}

/* 車速を送り、車の状態を知らせる SWC（SWR-040・SWR-036）。
 * 止まっていても送り続ける。届かないことを、受け手が「分からない」とみなせるため */
#include "Rte.h"

void SpeedSender_Step(void)
{
    static VehicleSpeed_t speed;
    Std_ReturnType result;

    speed = VEHICLESPEED_UNKNOWN;
    result = Rte_Read_SpeedSender_SpeedInput(&speed);
    if (result != E_OK)
    {
        speed = VEHICLESPEED_UNKNOWN;
    }
    else
    {
        /* 読めた値を、そのまま送る */
    }
    /* 送れなかったことは、BSW が Dem に記録する。次の周期に、新しい値を送る */
    (void)Rte_Write_SpeedSender_SpeedOutput(speed);
}

/* 車速の送信と分けるのは、送る周期を待たず、走り出したことを早く知らせるため。
 * 決め方は、ecu_b の SmartUnlock.c の ToMotion と同じにする。変えるときは、両方を直す */
void SpeedSender_ReportMotion(void)
{
    static VehicleSpeed_t speed;
    VehicleMotion_t motion;
    Std_ReturnType result;
    bool unknown;

    speed = VEHICLESPEED_UNKNOWN;
    motion = VEHICLEMOTION_STOPPED;
    result = Rte_Read_SpeedSender_SpeedInput(&speed);
    unknown = (result != E_OK) || (speed == VEHICLESPEED_UNKNOWN);
    if (unknown == true)
    {
        motion = VEHICLEMOTION_UNKNOWN;
    }
    else if (speed >= SPEEDSENDER_MOVING_SPEED_KMH)
    {
        motion = VEHICLEMOTION_MOVING;
    }
    else
    {
        /* 停車中 */
    }
    (void)Rte_Write_SpeedSender_VehicleMotion(motion); /* 失敗しない。BSW が値を確かめる */
}

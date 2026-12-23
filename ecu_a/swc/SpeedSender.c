/* 車速を送る SWC（SWR-040）。
 * 止まっていても送り続ける。届かないことを、受け手が「分からない」とみなせるため */
#include "Rte.h"

void SpeedSender_Step(void)
{
    VehicleSpeed_t speed = VEHICLESPEED_UNKNOWN;

    if (Rte_Read_SpeedSender_SpeedInput(&speed) != E_OK)
    {
        speed = VEHICLESPEED_UNKNOWN;
    }
    /* 送れなかったことは、BSW が Dem に記録する。次の周期に、新しい値を送る */
    (void)Rte_Write_SpeedSender_SpeedOutput(speed);
}

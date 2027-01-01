/* 車速を送り、車の状態と、入力の故障を知らせる SWC（SWR-040・SWR-036・SWR-050）。
 * 止まっていても送り続ける。届かないことを、受け手が「分からない」とみなせるため */
#include "Rte.h"

static FaultState_t JudgeArrival(Std_ReturnType result);
static void ReportInputFault(Std_ReturnType result);

/* 単体テストが戻せるように、ファイルの範囲に置く */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static FaultState_t InputFault; /* 0 の FAULTSTATE_NONE から始まる */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static uint32_t WaitedCount; /* 起動してから、一度も届いていない間に呼ばれた回数 */

/* 読んだときの戻り値から、届いていないかを決める。起動の直後は、決めた時間まで待つ。
 * 数え方は、ecu_b の SmartUnlock.c の JudgeArrival と同じにする。変えるときは、両方を直す */
static FaultState_t JudgeArrival(Std_ReturnType result)
{
    FaultState_t now;

    now = FAULTSTATE_NONE;
    if (result == RTE_E_MAX_AGE_EXCEEDED)
    {
        now = FAULTSTATE_ACTIVE;
    }
    else if (result == RTE_E_NEVER_RECEIVED)
    {
        if (WaitedCount < SPEEDSENDER_REPORTMOTION_INPUT_START_WAIT_COUNT)
        {
            WaitedCount++;
        }
        else
        {
            /* 待つ時間は過ぎた。数え続けると、0 に戻ってしまう */
        }
        if (WaitedCount >= SPEEDSENDER_REPORTMOTION_INPUT_START_WAIT_COUNT)
        {
            now = FAULTSTATE_ACTIVE;
        }
        else
        {
            /* 起動の直後。まだ待つ */
        }
    }
    else
    {
        /* 届いている */
    }
    return now;
}

/* 車速の入力が届かないことを、変わったときだけ知らせる（SWR-050）。疑うのは、センサーと配線。 */
static void ReportInputFault(Std_ReturnType result)
{
    FaultState_t now;

    now = JudgeArrival(result);
    if (now != InputFault)
    {
        InputFault = now;
        (void)Rte_Write_SpeedSender_SpeedInputFault(now); /* 決まった値だけを書くので、断られない */
    }
    else
    {
        /* 前と同じ */
    }
}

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
    speed = 0U;
}

/* 車速の送信と分けるのは、送る周期を待たず、走り出したことを早く知らせるため。
 * 決め方は、ecu_b の SmartUnlock.c の ToMotion と同じにする。変えるときは、両方を直す */
void SpeedSender_ReportMotion(void)
{
    static VehicleSpeed_t speed;
    VehicleMotion_t motion;
    Std_ReturnType result;

    speed = VEHICLESPEED_UNKNOWN;
    motion = VEHICLEMOTION_STOPPED;
    result = Rte_Read_SpeedSender_SpeedInput(&speed);
    ReportInputFault(result);
    if ((result != E_OK) || (speed == VEHICLESPEED_UNKNOWN))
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
    speed = 0U;
}

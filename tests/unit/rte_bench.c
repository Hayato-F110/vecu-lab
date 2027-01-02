/* rte_bench.h の中身 */
#include "rte_bench.h"

#include <string.h>

#include "BswM.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "unity.h"

#define PAYLOAD_LENGTH (8)

static const uint32_t *Clock;      /* 試験が持つ、周期の番号 */
static Std_ReturnType SpeedResult; /* 車速を最後に読んだときの戻り値 */

uint32_t Os_GetTick(void)
{
    uint32_t tick;

    tick = *Clock;
    return tick;
}

/* 出力と車の状態は test_rte_output.c で見る */
Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result;

    (void)ioIndex;
    (void)value;
    result = E_OK;
    return result;
}

void BswM_SetVehicleMotion(uint8_t motion)
{
    (void)motion;
}

void RteBench_UseClock(const uint32_t *tick)
{
    TEST_ASSERT_NOT_NULL(tick);
    Clock = tick;
}

Std_ReturnType RteBench_Receive(uint8_t speed)
{
    Std_ReturnType result;
    static uint8_t payload[PAYLOAD_LENGTH];

    payload[0] = speed;
    result = Rte_OnMessage(VEHICLE_SPEED, payload);
    explicit_bzero(payload, PAYLOAD_LENGTH);
    return result;
}

uint8_t RteBench_ReadSpeed(void)
{
    static VehicleSpeed_t speed;
    VehicleSpeed_t result;

    speed = 0U;
    SpeedResult = Rte_Read_SmartUnlock_VehicleSpeed(&speed);
    TEST_ASSERT_NOT_EQUAL_UINT8(E_NOT_OK, SpeedResult);
    result = speed;
    speed = 0U;
    return result;
}

void RteBench_AssertSpeed(Std_ReturnType result, uint8_t speed)
{
    uint8_t read;

    read = RteBench_ReadSpeed();
    TEST_ASSERT_EQUAL_UINT8(speed, read);
    TEST_ASSERT_EQUAL_UINT8(result, SpeedResult);
}

void RteBench_AssertArrived(void)
{
    (void)RteBench_ReadSpeed(); /* 値は見ない。戻り値だけを見る */
    TEST_ASSERT_EQUAL_UINT8(E_OK, SpeedResult);
}

uint8_t RteBench_ReadDoor(void)
{
    static DoorState_t door;
    DoorState_t result;

    door = DOORSTATE_OPEN;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    result = door;
    door = 0U;
    return result;
}

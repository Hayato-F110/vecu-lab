/* 生成した RTE（ecu_b）の単体テスト。SWC が書いた値を、出力と BSW へ渡すまで */
#include "BswM.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Rte.h"
#include "count.h"
#include "unity.h"

#define UNLOCK_DENIED (0U) /* 同じ設定の、io につなぐ口の順 */
#define LOCK_COMMAND (2U)
#define DOOR_FAULT (3U)
#define SPEED_LOST_FAULT (4U)
#define MOTIONS (4U)
#define NOT_A_LOCK (2U) /* 決まりにない値（下も同じ） */
#define NOT_A_FAULT (2U)
#define DENIED_NOTHING (0U) /* 断っていない、を表す値 */
#define NOT_A_DENIAL (4U)

static void SWR015_undefined_output_is_not_written(void);
static void SWR015_output_goes_to_its_own_place(void);
static void SWR015_output_failure_is_returned(void);
static void SWR036_motion_reaches_bsw(void);

static uint32_t IoWrites;
static uint8_t WrittenIo;
static uint8_t IoValue;
static Std_ReturnType IoResult;
static uint8_t SavedMotion;

/* 受ける側の期限は test_rte.c で見る */
uint32_t Os_GetTick(void)
{
    uint32_t tick;

    tick = 0U;
    return tick;
}

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    WrittenIo = ioIndex;
    IoValue = value;
    Count_Up(&IoWrites);
    return IoResult;
}

void BswM_SetVehicleMotion(uint8_t motion)
{
    SavedMotion = motion;
}

void setUp(void)
{
    IoResult = E_OK;
}

void tearDown(void)
{
}

/* 決まりにない値は、錠・記録の出力に届かない */
static void SWR015_undefined_output_is_not_written(void)
{
    IoWrites = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SmartUnlock_LockOutput(NOT_A_LOCK));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SmartUnlock_DoorFault(NOT_A_FAULT));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Send_SmartUnlock_UnlockDenied(DENIED_NOTHING));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Send_SmartUnlock_UnlockDenied(NOT_A_DENIAL));
    TEST_ASSERT_EQUAL_UINT32(0U, IoWrites);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK));
    TEST_ASSERT_EQUAL_UINT32(1U, IoWrites);
}

/* 錠・異常・断った理由を、取り違えずに、それぞれの出力へ書く */
static void SWR015_output_goes_to_its_own_place(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_UNLOCK));
    TEST_ASSERT_EQUAL_UINT8(LOCK_COMMAND, WrittenIo);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, IoValue);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK));
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, IoValue);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_DoorFault(FAULTSTATE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(DOOR_FAULT, WrittenIo);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, IoValue);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_SpeedLostFault(FAULTSTATE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(SPEED_LOST_FAULT, WrittenIo);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_SPEED_UNKNOWN));
    TEST_ASSERT_EQUAL_UINT8(UNLOCK_DENIED, WrittenIo);
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, IoValue);
}

/* 書けなかったことを、SWC に隠さない */
static void SWR015_output_failure_is_returned(void)
{
    IoResult = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK));
    IoResult = E_OK;
}

/* 決まりにない値も BSW へ渡す。ここで捨てると、BSW に前の「停車中」が残る */
static void SWR036_motion_reaches_bsw(void)
{
    uint32_t i;
    static const uint8_t motions[MOTIONS] = {VEHICLEMOTION_STOPPED, 3U, VEHICLEMOTION_MOVING,
                                             VEHICLEMOTION_UNKNOWN};

    for (i = 0U; i < MOTIONS; i++)
    {
        SavedMotion = 0xEEU;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_VehicleMotion(motions[i]));
        TEST_ASSERT_EQUAL_UINT8(motions[i], SavedMotion);
    }
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR015_undefined_output_is_not_written);
    RUN_TEST(SWR015_output_goes_to_its_own_place);
    RUN_TEST(SWR015_output_failure_is_returned);
    RUN_TEST(SWR036_motion_reaches_bsw);
    failed = UNITY_END();
    return failed;
}

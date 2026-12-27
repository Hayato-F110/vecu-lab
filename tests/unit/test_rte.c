/* 生成した RTE（ecu_b）の単体テスト。CAN から届いた値を、SWC が読むまで */
#include <stddef.h>

#include "BswM.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Rte.h"
#include "Rte_Cbk.h"
#include "Std_Types.h"
#include "unity.h"

#define UNLOCK_CMD (0U) /* この ECU が送受信するものだけの、config/system.yaml の messages の順 */
#define VEHICLE_SPEED (5U)
#define UNLOCK_DENIED (0U) /* 同じ設定の、io につなぐ口の順 */
#define DOOR_STATE (1U)
#define LOCK_COMMAND (2U)
#define DOOR_FAULT (3U)
#define PAYLOAD_LENGTH (8)
#define NO_SUCH_INDEX (200U) /* 設定にない番号 */

static uint32_t Tick;
static uint32_t IoWrites;
static uint8_t IoIndex;
static uint8_t IoValue;

uint32_t Os_GetTick(void)
{
    return Tick;
}

static Std_ReturnType IoResult = E_OK;

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    IoIndex = ioIndex;
    IoValue = value;
    IoWrites++;
    return IoResult;
}

static uint8_t Motion;

void BswM_SetVehicleMotion(uint8_t motion)
{
    Motion = motion;
}

void setUp(void)
{
    Rte_Start();
}

void tearDown(void)
{
}

/* 問いは1回きりなので、2つの要求を CAN から続けて届けることはできない。RTE に直に入れて確かめる */
static void SWR002_request_is_not_erased_by_following_none(void)
{
    const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    const uint8_t none[PAYLOAD_LENGTH] = {KEYREQUEST_NONE};
    KeyRequest_t value = KEYREQUEST_NONE;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, none));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, value);
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
}

static Std_ReturnType Receive(uint8_t speed)
{
    const uint8_t payload[PAYLOAD_LENGTH] = {speed};

    return Rte_OnMessage(VEHICLE_SPEED, payload);
}

static uint8_t ReadSpeed(void)
{
    VehicleSpeed_t speed = 0U;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_VehicleSpeed(&speed));
    return speed;
}

static void SWR042_never_received(void)
{
    Tick = 1U; /* 起動の直後。「0 のときに受け取った」とみなさない */
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    Tick = 1000U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
}

/* 起動のたびに、前の値を残さない。まだ届いていない値は「分からない」 */
static void SWR042_start_forgets_old_values(void)
{
    const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    KeyRequest_t request = KEYREQUEST_NONE;
    DoorState_t door = DOORSTATE_CLOSED;

    Tick = 1U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(1U));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    Rte_Start();
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, door);
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&request));
}

/* 渡す先・読む先がなければ断る。届いている出来事は消さない */
static void SWR015_null_is_refused(void)
{
    const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    KeyRequest_t request = KEYREQUEST_NONE;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage(UNLOCK_CMD, NULL));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Read_SmartUnlock_VehicleSpeed(NULL));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Receive_SmartUnlock_UnlockRequest(NULL));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_SmartUnlock_UnlockRequest(&request));
    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, request);
}

/* 500 ms は、10 ms の周期で 50 回。値を設定から読まずに書く */
static void SWR042_expires_exactly_at_max_age(void)
{
    Tick = 2000U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(3U));
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
    Tick = 2049U;
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
    Tick = 2050U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(4U));
    TEST_ASSERT_EQUAL_UINT8(4U, ReadSpeed());
    Tick = 2090U; /* 同じ値でも、受け取るたびに数え直す */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(4U));
    Tick = 2139U;
    TEST_ASSERT_EQUAL_UINT8(4U, ReadSpeed());
    Tick = 2140U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
}

static void SWR042_tick_wraparound(void)
{
    Tick = UINT32_MAX - 9U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(3U));
    Tick = 39U; /* 49 回あと */
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
    Tick = 40U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
}

static void SWR042_expired_value_never_revives(void)
{
    Tick = 5000U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(3U));
    Tick = 5050U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    Tick = 5000U; /* 時計が丸一周した（約497日） */
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
}

static void SWR042_range_boundaries(void)
{
    const uint8_t valid[] = {0U, 1U, 249U, 250U, 254U};
    const uint8_t invalid[] = {251U, 252U, 253U, 255U};

    Tick = 6000U;
    for (uint32_t i = 0U; i < sizeof(valid); i++)
    {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(valid[i]));
        TEST_ASSERT_EQUAL_UINT8(valid[i], ReadSpeed());
    }
    for (uint32_t i = 0U; i < sizeof(invalid); i++)
    {
        /* 認証に通った範囲外の値では、前の値を残さない */
        TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(0U));
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Receive(invalid[i]));
        TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    }
}

static void SWR042_other_state_does_not_expire(void)
{
    DoorState_t door = DOORSTATE_UNKNOWN;

    Tick = 7000U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    Tick = 1000000U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_CLOSED, door);
}

/* 決まりにない値は、錠・記録の出力に届かない */
static void SWR015_undefined_output_is_not_written(void)
{
    IoWrites = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SmartUnlock_LockOutput(2U));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SmartUnlock_DoorFault(2U));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Send_SmartUnlock_UnlockDenied(0U));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Send_SmartUnlock_UnlockDenied(3U));
    TEST_ASSERT_EQUAL_UINT32(0U, IoWrites);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK));
    TEST_ASSERT_EQUAL_UINT32(1U, IoWrites);
}

/* 錠・異常・断った理由を、取り違えずに、それぞれの出力へ書く */
static void SWR015_output_goes_to_its_own_place(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_UNLOCK));
    TEST_ASSERT_EQUAL_UINT8(LOCK_COMMAND, IoIndex);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, IoValue);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK));
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, IoValue);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_DoorFault(FAULTSTATE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(DOOR_FAULT, IoIndex);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, IoValue);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Send_SmartUnlock_UnlockDenied(UNLOCKDENIED_SPEED_UNKNOWN));
    TEST_ASSERT_EQUAL_UINT8(UNLOCK_DENIED, IoIndex);
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, IoValue);
}

/* 書けなかったことを、SWC に隠さない */
static void SWR015_output_failure_is_returned(void)
{
    IoResult = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK));
    IoResult = E_OK;
}

/* 信号は、中身の決まった位置（0 バイト目）だけから読む */
static void SWR015_signal_is_read_from_its_byte(void)
{
    const uint8_t speed[PAYLOAD_LENGTH] = {7U, 9U, 9U, 9U, 9U, 9U, 9U, 9U};
    const uint8_t request[PAYLOAD_LENGTH] = {KEYREQUEST_NONE, KEYREQUEST_UNLOCK, KEYREQUEST_UNLOCK};
    KeyRequest_t value = KEYREQUEST_NONE;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(VEHICLE_SPEED, speed));
    TEST_ASSERT_EQUAL_UINT8(7U, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, request));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
}

/* 開いているかが読めないドアを、前の「閉」のままにしない */
static void SWR015_undefined_door_becomes_unknown(void)
{
    DoorState_t door = DOORSTATE_CLOSED;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(DOOR_STATE, 3U));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, door);
}

static void SWR015_undefined_request_is_not_delivered(void)
{
    const uint8_t undefined[PAYLOAD_LENGTH] = {2U};
    KeyRequest_t value = KEYREQUEST_NONE;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage(UNLOCK_CMD, undefined));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
}

/* 知らない番号の値を、別の入力の値として扱わない */
static void SWR015_unknown_index_is_rejected(void)
{
    const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    KeyRequest_t value = KEYREQUEST_NONE;
    DoorState_t door = DOORSTATE_UNKNOWN;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_OPEN));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage(NO_SUCH_INDEX, unlock));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(NO_SUCH_INDEX, DOORSTATE_CLOSED));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_OPEN, door);
}

/* 新しい車速が届いたのに渡せないときは、前の「停車中」を使い続けない。要求は、消さない */
static void SWR042_lost_message_becomes_unknown(void)
{
    const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    KeyRequest_t value = KEYREQUEST_NONE;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(0U));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    Rte_OnMessageLost(UNLOCK_CMD);
    Rte_OnMessageLost(NO_SUCH_INDEX);
    TEST_ASSERT_EQUAL_UINT8(0U, ReadSpeed());
    Rte_OnMessageLost(VEHICLE_SPEED);
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(3U)); /* 次の正規の車速は使う */
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
}

/* 決まりにない値も BSW へ渡す。ここで捨てると、BSW に前の「停車中」が残る */
static void SWR036_motion_reaches_bsw(void)
{
    static const uint8_t motions[] = {VEHICLEMOTION_STOPPED, 3U, VEHICLEMOTION_MOVING, VEHICLEMOTION_UNKNOWN};

    for (uint32_t i = 0U; i < sizeof(motions); i++)
    {
        Motion = 0xEEU;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SmartUnlock_VehicleMotion(motions[i]));
        TEST_ASSERT_EQUAL_UINT8(motions[i], Motion);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR042_never_received);
    RUN_TEST(SWR042_start_forgets_old_values);
    RUN_TEST(SWR042_expires_exactly_at_max_age);
    RUN_TEST(SWR042_tick_wraparound);
    RUN_TEST(SWR042_expired_value_never_revives);
    RUN_TEST(SWR042_range_boundaries);
    RUN_TEST(SWR042_other_state_does_not_expire);
    RUN_TEST(SWR042_lost_message_becomes_unknown);
    RUN_TEST(SWR002_request_is_not_erased_by_following_none);
    RUN_TEST(SWR015_null_is_refused);
    RUN_TEST(SWR015_undefined_output_is_not_written);
    RUN_TEST(SWR015_output_goes_to_its_own_place);
    RUN_TEST(SWR015_output_failure_is_returned);
    RUN_TEST(SWR015_signal_is_read_from_its_byte);
    RUN_TEST(SWR015_undefined_door_becomes_unknown);
    RUN_TEST(SWR015_undefined_request_is_not_delivered);
    RUN_TEST(SWR015_unknown_index_is_rejected);
    RUN_TEST(SWR036_motion_reaches_bsw);
    return UNITY_END();
}

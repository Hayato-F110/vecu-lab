/* 生成した RTE（ecu_b）の単体テスト。CAN から届いた値を、SWC が読むまで */
#include <stddef.h>
#include <string.h>

#include "BswM.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Rte.h"
#include "Rte_Cbk.h"
#include "count.h"
#include "unity.h"

#define UNLOCK_CMD (0U) /* この ECU が送受信するものだけの、config/system.yaml の messages の順 */
#define VEHICLE_SPEED (5U)
#define UNLOCK_DENIED (0U) /* 同じ設定の、io につなぐ口の順 */
#define DOOR_STATE (1U)
#define LOCK_COMMAND (2U)
#define DOOR_FAULT (3U)
#define PAYLOAD_LENGTH (8)
#define VALID_SPEEDS (5U) /* 見本の数 */
#define INVALID_SPEEDS (4U)
#define MOTIONS (4U)
#define DOOR_MAX_AGE (20U) /* 200 ms は、10 ms の周期で 20 回。設定から読まずに書く */
#define SOME_TICK (7000U)
#define LAST_VALID_AGE (19U)
#define SECOND_TICK (7019U)
#define NO_SUCH_INDEX (200U) /* 設定にない番号 */
#define SPEED_0 (0U)
#define SPEED_1 (1U)
#define SPEED_3 (3U)
#define SPEED_4 (4U)
#define NOT_A_LOCK (2U) /* 決まりにない値（下も同じ） */
#define NOT_A_FAULT (2U)
#define DENIED_NOTHING (0U) /* 断っていない、を表す値 */
#define NOT_A_DENIAL (3U)
#define NOT_A_DOOR (3U)

static void constants_agree(void);
static void SWR002_request_is_not_erased_by_following_none(void);
static Std_ReturnType Receive(uint8_t speed);
static uint8_t ReadSpeed(void);
static void SWR042_never_received(void);
static void SWR042_start_forgets_old_values(void);
static void SWR015_null_is_refused(void);
static void SWR042_expires_exactly_at_max_age(void);
static void SWR042_tick_wraparound(void);
static void SWR042_expired_value_never_revives(void);
static void SWR042_range_boundaries(void);
static uint8_t ReadDoor(void);
static void SWR007_door_expires_exactly_at_max_age(void);
static void SWR007_door_tick_wraparound(void);
static void SWR007_expired_door_never_revives(void);
static void SWR015_undefined_output_is_not_written(void);
static void SWR015_output_goes_to_its_own_place(void);
static void SWR015_output_failure_is_returned(void);
static void SWR015_signal_is_read_from_its_byte(void);
static void SWR015_undefined_door_becomes_unknown(void);
static void SWR015_undefined_request_is_not_delivered(void);
static void SWR015_unknown_index_is_rejected(void);
static void SWR042_lost_message_becomes_unknown(void);
static void SWR036_motion_reaches_bsw(void);

static uint32_t Tick;
static uint32_t IoWrites;
static uint8_t WrittenIo;
static uint8_t IoValue;

static Std_ReturnType IoResult;

static uint8_t SavedMotion;

uint32_t Os_GetTick(void)
{
    return Tick;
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
    Rte_Start();
}

void tearDown(void)
{
}

/* 問いは1回きりなので、2つの要求を CAN から続けて届けることはできない。RTE に直に入れて確かめる */
static void SWR002_request_is_not_erased_by_following_none(void)
{
    static const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    static const uint8_t none[PAYLOAD_LENGTH] = {KEYREQUEST_NONE};
    static KeyRequest_t value;

    value = KEYREQUEST_NONE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, none));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, value);
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    value = 0U;
}

static Std_ReturnType Receive(uint8_t speed)
{
    Std_ReturnType result;
    static uint8_t payload[PAYLOAD_LENGTH];

    payload[0] = speed;
    result = Rte_OnMessage(VEHICLE_SPEED, payload);
    explicit_bzero(payload, PAYLOAD_LENGTH);
    return result;
}

static uint8_t ReadSpeed(void)
{
    static VehicleSpeed_t speed;
    VehicleSpeed_t result;

    speed = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_VehicleSpeed(&speed));
    result = speed;
    speed = 0U;
    return result;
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
    static const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    static KeyRequest_t request;
    static DoorState_t door;

    request = KEYREQUEST_NONE;
    door = DOORSTATE_CLOSED;
    Tick = 1U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_1));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    Rte_Start();
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, door);
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&request));
    request = 0U;
    door = 0U;
}

/* 渡す先・読む先がなければ断る。届いている出来事は消さない */
static void SWR015_null_is_refused(void)
{
    static const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    static KeyRequest_t request;

    request = KEYREQUEST_NONE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage(UNLOCK_CMD, NULL));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Read_SmartUnlock_VehicleSpeed(NULL));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Receive_SmartUnlock_UnlockRequest(NULL));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_SmartUnlock_UnlockRequest(&request));
    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, request);
    request = 0U;
}

/* 500 ms は、10 ms の周期で 50 回。値を設定から読まずに書く */
static void SWR042_expires_exactly_at_max_age(void)
{
    Tick = 2000U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_3));
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
    Tick = 2049U;
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
    Tick = 2050U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_4));
    TEST_ASSERT_EQUAL_UINT8(4U, ReadSpeed());
    Tick = 2090U; /* 同じ値でも、受け取るたびに数え直す */
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_4));
    Tick = 2139U;
    TEST_ASSERT_EQUAL_UINT8(4U, ReadSpeed());
    Tick = 2140U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
}

static void SWR042_tick_wraparound(void)
{
    Tick = UINT32_MAX - 9U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_3));
    Tick = 39U; /* 49 回あと */
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
    Tick = 40U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
}

static void SWR042_expired_value_never_revives(void)
{
    Tick = 5000U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_3));
    Tick = 5050U;
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    Tick = 5000U; /* 時計が丸一周した（約497日） */
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
}

static void SWR042_range_boundaries(void)
{
    uint32_t i;
    static const uint8_t valid[VALID_SPEEDS] = {0U, 1U, 249U, 250U, 254U};
    static const uint8_t invalid[INVALID_SPEEDS] = {251U, 252U, 253U, 255U};

    Tick = 6000U;
    for (i = 0U; i < VALID_SPEEDS; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(valid[i]));
        TEST_ASSERT_EQUAL_UINT8(valid[i], ReadSpeed());
    }
    for (i = 0U; i < INVALID_SPEEDS; i++)
    {
        /* 認証に通った範囲外の値では、前の値を残さない */
        TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_0));
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Receive(invalid[i]));
        TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    }
}

static uint8_t ReadDoor(void)
{
    static DoorState_t door;
    DoorState_t result;

    door = DOORSTATE_OPEN;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    result = door;
    door = 0U;
    return result;
}

static void SWR007_door_expires_exactly_at_max_age(void)
{
    Tick = SOME_TICK;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    Tick = SECOND_TICK;
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_CLOSED, ReadDoor());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED)); /* 同じ値でも数え直す */
    Tick = SECOND_TICK + LAST_VALID_AGE;
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_CLOSED, ReadDoor());
    Tick = SECOND_TICK + DOOR_MAX_AGE;
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, ReadDoor());
}

static void SWR007_door_tick_wraparound(void)
{
    Tick = UINT32_MAX;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    Tick = LAST_VALID_AGE - 1U; /* 19 回あと。最大値の次は 0 */
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_CLOSED, ReadDoor());
    Tick = LAST_VALID_AGE;
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, ReadDoor());
}

static void SWR007_expired_door_never_revives(void)
{
    Tick = SOME_TICK;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    Tick = SOME_TICK + DOOR_MAX_AGE;
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, ReadDoor());
    Tick = SOME_TICK; /* 時計が丸一周した（約497日） */
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, ReadDoor());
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

/* 信号は、中身の決まった位置（0 バイト目）だけから読む */
static void SWR015_signal_is_read_from_its_byte(void)
{
    static const uint8_t speed[PAYLOAD_LENGTH] = {7U, 9U, 9U, 9U, 9U, 9U, 9U, 9U};
    static const uint8_t request[PAYLOAD_LENGTH] = {KEYREQUEST_NONE, KEYREQUEST_UNLOCK, KEYREQUEST_UNLOCK};
    static KeyRequest_t value;

    value = KEYREQUEST_NONE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(VEHICLE_SPEED, speed));
    TEST_ASSERT_EQUAL_UINT8(7U, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, request));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    value = 0U;
}

/* 開いているかが読めないドアを、前の「閉」のままにしない */
static void SWR015_undefined_door_becomes_unknown(void)
{
    static DoorState_t door;

    door = DOORSTATE_CLOSED;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(DOOR_STATE, NOT_A_DOOR));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, door);
    door = 0U;
}

static void SWR015_undefined_request_is_not_delivered(void)
{
    static const uint8_t undefined[PAYLOAD_LENGTH] = {2U};
    static KeyRequest_t value;

    value = KEYREQUEST_NONE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage(UNLOCK_CMD, undefined));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    value = 0U;
}

/* 知らない番号の値を、別の入力の値として扱わない */
static void SWR015_unknown_index_is_rejected(void)
{
    static const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    static KeyRequest_t value;
    static DoorState_t door;

    value = KEYREQUEST_NONE;
    door = DOORSTATE_UNKNOWN;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_OPEN));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage(NO_SUCH_INDEX, unlock));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(NO_SUCH_INDEX, DOORSTATE_CLOSED));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SmartUnlock_DoorInput(&door));
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_OPEN, door);
    value = 0U;
    door = 0U;
}

/* 新しい車速が届いたのに渡せないときは、前の「停車中」を使い続けない。要求は、消さない */
static void SWR042_lost_message_becomes_unknown(void)
{
    static const uint8_t unlock[PAYLOAD_LENGTH] = {KEYREQUEST_UNLOCK};
    static KeyRequest_t value;

    value = KEYREQUEST_NONE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_0));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    Rte_OnMessageLost(UNLOCK_CMD);
    Rte_OnMessageLost(NO_SUCH_INDEX);
    TEST_ASSERT_EQUAL_UINT8(0U, ReadSpeed());
    Rte_OnMessageLost(VEHICLE_SPEED);
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, ReadSpeed());
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Receive(SPEED_3)); /* 次の正規の車速は使う */
    TEST_ASSERT_EQUAL_UINT8(3U, ReadSpeed());
    value = 0U;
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

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(DOOR_MAX_AGE - 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, LAST_VALID_AGE);
    expected = (uint64_t)(SOME_TICK + LAST_VALID_AGE);
    TEST_ASSERT_EQUAL_UINT64(expected, SECOND_TICK);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR042_never_received);
    RUN_TEST(SWR042_start_forgets_old_values);
    RUN_TEST(SWR042_expires_exactly_at_max_age);
    RUN_TEST(SWR042_tick_wraparound);
    RUN_TEST(SWR042_expired_value_never_revives);
    RUN_TEST(SWR042_range_boundaries);
    RUN_TEST(SWR007_door_expires_exactly_at_max_age);
    RUN_TEST(SWR007_door_tick_wraparound);
    RUN_TEST(SWR007_expired_door_never_revives);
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
    failed = UNITY_END();
    return failed;
}

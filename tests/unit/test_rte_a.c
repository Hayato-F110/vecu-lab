/* 生成した RTE（ecu_a）の単体テスト（SWR-015・SWR-036・SWR-040・SWR-050）。決まりにない値を、CAN
 * に送らない・SWC に渡さない */
#include "BswM.h"
#include "Bsw_Cfg.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Rte.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "count.h"
#include "unity.h"

#include <string.h>

#define KEY_INPUT (0U) /* config/system.yaml の、io につなぐ口の順 */
#define SPEED_INPUT (1U)
#define SPEED_INPUT_FAULT (2U)
#define NO_SUCH_INPUT (200U) /* 設定にない番号 */
#define UNLOCK_CMD (0U)      /* この ECU が送受信するものだけの、messages の順 */
#define VEHICLE_SPEED (5U)
#define TOO_FAST (251U) /* 設定の範囲の、すぐ外 */
#define SOME_SPEED (77U)
#define NOT_SET (0xEEU) /* どの名前の値とも違う値 */
#define MOTIONS (4U)
#define SOME_TICK (3000U)
#define TICK_190_MS (3019U)
#define TICK_200_MS (3020U)
#define SKIPPED (100U) /* 1秒分 */
#define RUN_10 (10U)   /* 動いた周期の数 */
#define RUN_9 (9U)
#define ONE_TICK (1U)
#define OUT_OF_RANGE (2U)
#define VALUE_ON (1U)
#define NUMBERS (256U) /* 1バイトで表せる番号の数 */

static void SWR015_undefined_value_is_not_sent(void);
static void SWR015_value_goes_to_its_own_message(void);
static void SWR015_send_failure_is_returned(void);
static void SWR015_input_goes_to_its_own_port(void);
static void SWR015_undefined_key_operation_is_not_delivered(void);
static void SWR015_key_operation_is_delivered_once(void);
static void SWR015_ecu_a_takes_nothing_from_can(void);
static Std_ReturnType ReadSpeed(VehicleSpeed_t expected);
static void SWR040_old_input_is_unknown(void);
static void SWR050_undefined_input_is_not_arrival(void);
static void SWR050_stopped_time_is_not_silence(void);
static void SWR036_motion_reaches_bsw(void);
static void SWR050_fault_goes_to_its_own_place(void);

static uint32_t Tick;
static uint32_t Transmits;
static uint8_t SentIndex;
static uint8_t SentPayload[BSW_MAX_PAYLOAD];
static Std_ReturnType TransmitResult;
static uint8_t SavedMotion;
static uint8_t WrittenIo;
static uint8_t IoValue;

uint32_t Os_GetTick(void)
{
    return Tick;
}

Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload)
{
    TEST_ASSERT_NOT_NULL(payload);
    SentIndex = messageIndex;
    (void)memcpy(SentPayload, payload, BSW_MAX_PAYLOAD);
    Count_Up(&Transmits);
    return TransmitResult;
}

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result;

    WrittenIo = ioIndex;
    IoValue = value;
    result = E_OK;
    return result;
}

void BswM_SetVehicleMotion(uint8_t motion)
{
    SavedMotion = motion;
}

void setUp(void)
{
    Tick = 0U;
    Transmits = 0U;
    TransmitResult = E_OK;
    Rte_Start();
}

void tearDown(void)
{
}

static void SWR015_undefined_value_is_not_sent(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Send_KeyReceiver_UnlockRequest(OUT_OF_RANGE));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SpeedSender_SpeedOutput(TOO_FAST));
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Send_KeyReceiver_UnlockRequest(KEYREQUEST_UNLOCK));
    TEST_ASSERT_EQUAL_UINT32(1U, Transmits);
}

/* 番号・値を取り違えない。信号のない所は 0 で送り、前の値や、ごみを漏らさない */
static void SWR015_value_goes_to_its_own_message(void)
{
    static uint8_t expected[BSW_MAX_PAYLOAD];

    explicit_bzero(expected, BSW_MAX_PAYLOAD);
    expected[0] = KEYREQUEST_UNLOCK;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Send_KeyReceiver_UnlockRequest(KEYREQUEST_UNLOCK));
    TEST_ASSERT_EQUAL_UINT8(UNLOCK_CMD, SentIndex);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, SentPayload, BSW_MAX_PAYLOAD);
    expected[0] = SOME_SPEED;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SpeedSender_SpeedOutput(SOME_SPEED));
    TEST_ASSERT_EQUAL_UINT8(VEHICLE_SPEED, SentIndex);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, SentPayload, BSW_MAX_PAYLOAD);
    explicit_bzero(expected, BSW_MAX_PAYLOAD);
}

/* 送れなかったことを、SWC に隠さない */
static void SWR015_send_failure_is_returned(void)
{
    TransmitResult = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Send_KeyReceiver_UnlockRequest(KEYREQUEST_UNLOCK));
}

/* 2つの入力を取り違えない。読めない車速は「分からない」にする */
static void SWR015_input_goes_to_its_own_port(void)
{
    static KeyRequest_t key;
    static VehicleSpeed_t speed;

    key = KEYREQUEST_NONE;
    speed = 0U;
    TEST_ASSERT_EQUAL_UINT8(RTE_E_NEVER_RECEIVED, Rte_Read_SpeedSender_SpeedInput(&speed));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(SPEED_INPUT, VALUE_ON));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_KeyReceiver_KeyInput(&key));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SpeedSender_SpeedInput(&speed));
    TEST_ASSERT_EQUAL_UINT8(1U, speed);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(SPEED_INPUT, TOO_FAST));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Read_SpeedSender_SpeedInput(&speed));
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, speed);
    key = 0U;
    speed = 0U;
}

static void SWR015_undefined_key_operation_is_not_delivered(void)
{
    static KeyRequest_t value;

    value = KEYREQUEST_NONE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(KEY_INPUT, OUT_OF_RANGE));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_KeyReceiver_KeyInput(&value));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(NO_SUCH_INPUT, KEYREQUEST_UNLOCK));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_KeyReceiver_KeyInput(&value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(KEY_INPUT, KEYREQUEST_UNLOCK));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_KeyReceiver_KeyInput(&value));
    value = 0U;
}

/* 1回の操作は、1回だけ渡す。次の周期に、もう一度は渡さない */
static void SWR015_key_operation_is_delivered_once(void)
{
    static KeyRequest_t value;

    value = KEYREQUEST_NONE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(KEY_INPUT, KEYREQUEST_UNLOCK));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_KeyReceiver_KeyInput(&value));
    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, value);
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_KeyReceiver_KeyInput(&value));
    value = 0U;
}

/* ecu_a の SWC は、CAN から何も受け取らない。どの番号で届いても断る */
static void SWR015_ecu_a_takes_nothing_from_can(void)
{
    uint32_t i;
    static const uint8_t unlock[BSW_MAX_PAYLOAD] = {KEYREQUEST_UNLOCK};
    static KeyRequest_t value;

    value = KEYREQUEST_NONE;
    for (i = 0U; i < NUMBERS; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage((uint8_t)i, unlock));
    }
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_KeyReceiver_KeyInput(&value));
    value = 0U;
}

static Std_ReturnType ReadSpeed(VehicleSpeed_t expected)
{
    static VehicleSpeed_t speed;
    Std_ReturnType result;

    speed = NOT_SET;
    result = Rte_Read_SpeedSender_SpeedInput(&speed);
    TEST_ASSERT_EQUAL_UINT8(expected, speed);
    speed = 0U;
    return result;
}

/* 最後の入力から 190 ms は使い、200 ms は使わない。届き直せば、また使う。数は、設定から読まずに書く */
static void SWR040_old_input_is_unknown(void)
{
    TEST_ASSERT_EQUAL_UINT8(RTE_E_NEVER_RECEIVED, ReadSpeed(VEHICLESPEED_UNKNOWN));
    Tick = SOME_TICK;
    TEST_ASSERT_EQUAL_UINT8(RTE_E_NEVER_RECEIVED, ReadSpeed(VEHICLESPEED_UNKNOWN));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(SPEED_INPUT, SOME_SPEED));
    Tick = TICK_190_MS;
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSpeed(SOME_SPEED));
    Tick = TICK_200_MS;
    TEST_ASSERT_EQUAL_UINT8(RTE_E_MAX_AGE_EXCEEDED, ReadSpeed(VEHICLESPEED_UNKNOWN));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(SPEED_INPUT, SOME_SPEED));
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSpeed(SOME_SPEED));
}

/* でたらめを出し続けるセンサーは、届いていないのと同じ。「分からない」という値は、届いたとする */
static void SWR050_undefined_input_is_not_arrival(void)
{
    Tick = SOME_TICK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(SPEED_INPUT, TOO_FAST));
    TEST_ASSERT_EQUAL_UINT8(RTE_E_NEVER_RECEIVED, ReadSpeed(VEHICLESPEED_UNKNOWN));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(SPEED_INPUT, SOME_SPEED));
    Tick = TICK_190_MS;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(SPEED_INPUT, TOO_FAST));
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSpeed(VEHICLESPEED_UNKNOWN));
    Tick = TICK_200_MS;
    TEST_ASSERT_EQUAL_UINT8(RTE_E_MAX_AGE_EXCEEDED, ReadSpeed(VEHICLESPEED_UNKNOWN));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(SPEED_INPUT, VEHICLESPEED_UNKNOWN));
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSpeed(VEHICLESPEED_UNKNOWN));
}

/* 止まっていた時間で、正しいセンサーを疑わない。値は「分からない」になる（SWR-040） */
static void SWR050_stopped_time_is_not_silence(void)
{
    Tick = SOME_TICK;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(SPEED_INPUT, SOME_SPEED));
    Count_Advance(&Tick, RUN_10);
    Count_Advance(&Tick, SKIPPED);
    Rte_OnCyclesSkipped(SKIPPED);
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSpeed(VEHICLESPEED_UNKNOWN));
    Count_Advance(&Tick, RUN_9);
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSpeed(VEHICLESPEED_UNKNOWN));
    Count_Advance(&Tick, ONE_TICK);
    TEST_ASSERT_EQUAL_UINT8(RTE_E_MAX_AGE_EXCEEDED, ReadSpeed(VEHICLESPEED_UNKNOWN));
}

/* 決まりにない値も BSW へ渡す。ここで捨てると、BSW に前の「停車中」が残る */
static void SWR036_motion_reaches_bsw(void)
{
    uint32_t i;
    static const uint8_t motions[MOTIONS] = {VEHICLEMOTION_STOPPED, 3U, VEHICLEMOTION_MOVING,
                                             VEHICLEMOTION_UNKNOWN};

    for (i = 0U; i < MOTIONS; i++)
    {
        SavedMotion = NOT_SET;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SpeedSender_VehicleMotion(motions[i]));
        TEST_ASSERT_EQUAL_UINT8(motions[i], SavedMotion);
    }
}

static void SWR050_fault_goes_to_its_own_place(void)
{
    WrittenIo = NOT_SET;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SpeedSender_SpeedInputFault(OUT_OF_RANGE));
    TEST_ASSERT_EQUAL_UINT8(NOT_SET, WrittenIo);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SpeedSender_SpeedInputFault(FAULTSTATE_ACTIVE));
    TEST_ASSERT_EQUAL_UINT8(SPEED_INPUT_FAULT, WrittenIo);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, IoValue);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR015_undefined_value_is_not_sent);
    RUN_TEST(SWR015_value_goes_to_its_own_message);
    RUN_TEST(SWR015_send_failure_is_returned);
    RUN_TEST(SWR015_input_goes_to_its_own_port);
    RUN_TEST(SWR015_undefined_key_operation_is_not_delivered);
    RUN_TEST(SWR015_key_operation_is_delivered_once);
    RUN_TEST(SWR015_ecu_a_takes_nothing_from_can);
    RUN_TEST(SWR040_old_input_is_unknown);
    RUN_TEST(SWR050_undefined_input_is_not_arrival);
    RUN_TEST(SWR050_stopped_time_is_not_silence);
    RUN_TEST(SWR036_motion_reaches_bsw);
    RUN_TEST(SWR050_fault_goes_to_its_own_place);
    failed = UNITY_END();
    return failed;
}

/* 車速を送る SWC の単体テスト（SWR-036・SWR-040・SWR-050）。RTE を差し替え、1回の Step を 200 ms とみなす */
#include "Rte.h"
#include "count.h"
#include "unity.h"

#include "SpeedSender.c" /* NOLINT */

#define NOT_WRITTEN (0xFFU) /* まだ書かれていない。どの名前の値とも違う値 */
#define PERIODS (5U)
#define SPEEDS (6U)
#define CALLS_190_MS (19U)
#define CALLS_1_S (100U)

static void SWR040_sends_every_period(void);
static void SWR040_invalid_input_is_sent_as_unknown(void);
static void SWR036_reports_motion_every_period(void);
static void SWR036_unreadable_speed_is_unknown_motion(void);
static void Report(uint32_t count);
static void SWR050_lost_input_is_told_once_and_cleared(void);
static void SWR050_start_is_waited_for_200ms(void);

static VehicleSpeed_t Input;
static Std_ReturnType InputResult;
static VehicleSpeed_t Sent;
static uint32_t SendCount;
static VehicleMotion_t Motion;
static uint32_t MotionWrites;
static FaultState_t Fault;
static uint32_t FaultWrites;

Std_ReturnType Rte_Read_SpeedSender_SpeedInput(VehicleSpeed_t *value)
{
    TEST_ASSERT_NOT_NULL(value);
    *value = Input;
    return InputResult;
}

Std_ReturnType Rte_Write_SpeedSender_SpeedOutput(VehicleSpeed_t value)
{
    Std_ReturnType result;

    Sent = value;
    Count_Up(&SendCount);
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Write_SpeedSender_VehicleMotion(VehicleMotion_t value)
{
    Std_ReturnType result;

    Motion = value;
    Count_Up(&MotionWrites);
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Write_SpeedSender_SpeedInputFault(FaultState_t value)
{
    Std_ReturnType result;

    Fault = value;
    Count_Up(&FaultWrites);
    result = E_OK;
    return result;
}

void setUp(void)
{
    InputFault = FAULTSTATE_NONE;
    WaitedCount = 0U;
    Fault = NOT_WRITTEN;
    FaultWrites = 0U;
    Input = 0U;
    InputResult = E_OK;
    Sent = NOT_WRITTEN;
    SendCount = 0U;
    Motion = NOT_WRITTEN;
    MotionWrites = 0U;
}

void tearDown(void)
{
}

static void SWR040_sends_every_period(void)
{
    uint32_t i;

    for (i = 0U; i < PERIODS; i++)
    {
        SpeedSender_Step(); /* 入力が変わらなくても送る */
        TEST_ASSERT_EQUAL_UINT32(i + 1U, SendCount);
        TEST_ASSERT_EQUAL_UINT8(0U, Sent);
    }
    Input = 250U;
    SpeedSender_Step();
    TEST_ASSERT_EQUAL_UINT8(250U, Sent);
}

static void SWR040_invalid_input_is_sent_as_unknown(void)
{
    SpeedSender_Step();
    Input = VEHICLESPEED_UNKNOWN;
    SpeedSender_Step();
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, Sent);
    Input = 0U;
    InputResult = E_NOT_OK; /* 読めないときは、置かれた値も前の値も信じない */
    SpeedSender_Step();
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, Sent);
    TEST_ASSERT_EQUAL_UINT32(3U, SendCount);
}

/* 5 km/h は、設定から読まずに書く */
static void SWR036_reports_motion_every_period(void)
{
    uint32_t i;
    static const uint8_t speeds[SPEEDS] = {0U, 4U, 5U, 250U, VEHICLESPEED_UNKNOWN, 0U};
    static const uint8_t motions[SPEEDS] = {VEHICLEMOTION_STOPPED, VEHICLEMOTION_STOPPED,
                                            VEHICLEMOTION_MOVING,  VEHICLEMOTION_MOVING,
                                            VEHICLEMOTION_UNKNOWN, VEHICLEMOTION_STOPPED};

    for (i = 0U; i < SPEEDS; i++)
    {
        Input = speeds[i];
        SpeedSender_ReportMotion();
        TEST_ASSERT_EQUAL_UINT8(motions[i], Motion);
        TEST_ASSERT_EQUAL_UINT32(i + 1U, MotionWrites);
    }
    TEST_ASSERT_EQUAL_UINT32(0U, SendCount); /* 車速を送らない周期にも、状態は知らせる */
}

static void SWR036_unreadable_speed_is_unknown_motion(void)
{
    SpeedSender_ReportMotion();
    TEST_ASSERT_EQUAL_UINT8(VEHICLEMOTION_STOPPED, Motion);
    InputResult = E_NOT_OK;
    SpeedSender_ReportMotion();
    TEST_ASSERT_EQUAL_UINT8(VEHICLEMOTION_UNKNOWN, Motion);
}

/* 知らせる周期（10 ms）を count 回 */
static void Report(uint32_t count)
{
    uint32_t i;

    for (i = 0U; i < count; i++)
    {
        SpeedSender_ReportMotion();
    }
}

static void SWR050_lost_input_is_told_once_and_cleared(void)
{
    Report(CALLS_1_S);
    Input = VEHICLESPEED_UNKNOWN;
    Report(CALLS_1_S); /* 「分からない」が届いているのは、届かないのとは違う */
    TEST_ASSERT_EQUAL_UINT32(0U, FaultWrites);
    Input = 0U;
    InputResult = RTE_E_MAX_AGE_EXCEEDED;
    SpeedSender_Step(); /* 置かれた値を信じない。故障は、早い周期で知らせる */
    TEST_ASSERT_EQUAL_UINT8(VEHICLESPEED_UNKNOWN, Sent);
    TEST_ASSERT_EQUAL_UINT32(0U, FaultWrites);
    SpeedSender_ReportMotion();
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fault);
    TEST_ASSERT_EQUAL_UINT8(VEHICLEMOTION_UNKNOWN, Motion);
    Report(CALLS_1_S);
    TEST_ASSERT_EQUAL_UINT32(1U, FaultWrites);
    InputResult = E_OK;
    Report(CALLS_1_S);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fault);
    TEST_ASSERT_EQUAL_UINT32(2U, FaultWrites);
}

/* 200 ms は、設定から読まずに書く */
static void SWR050_start_is_waited_for_200ms(void)
{
    InputResult = RTE_E_NEVER_RECEIVED;
    Report(CALLS_190_MS);
    TEST_ASSERT_EQUAL_UINT32(0U, FaultWrites);
    SpeedSender_ReportMotion();
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fault);
    Report(CALLS_1_S);
    TEST_ASSERT_EQUAL_UINT32(1U, FaultWrites);
    InputResult = E_OK;
    SpeedSender_ReportMotion();
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fault);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR040_sends_every_period);
    RUN_TEST(SWR040_invalid_input_is_sent_as_unknown);
    RUN_TEST(SWR036_reports_motion_every_period);
    RUN_TEST(SWR036_unreadable_speed_is_unknown_motion);
    RUN_TEST(SWR050_lost_input_is_told_once_and_cleared);
    RUN_TEST(SWR050_start_is_waited_for_200ms);
    failed = UNITY_END();
    return failed;
}

/* 車速を送る SWC の単体テスト（SWR-036・SWR-040）。RTE を差し替え、1回の Step を 200 ms とみなす */
#include "Rte.h"
#include "count.h"
#include "unity.h"

#include "SpeedSender.c" /* NOLINT */

#define NOT_WRITTEN (0xFFU) /* まだ書かれていない。どの名前の値とも違う値 */
#define PERIODS (5U)
#define SPEEDS (6U)

static void SWR040_sends_every_period(void);
static void SWR040_invalid_input_is_sent_as_unknown(void);
static void SWR036_reports_motion_every_period(void);
static void SWR036_unreadable_speed_is_unknown_motion(void);

static VehicleSpeed_t Input;
static Std_ReturnType InputResult;
static VehicleSpeed_t Sent;
static uint32_t SendCount;
static VehicleMotion_t Motion;
static uint32_t MotionWrites;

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

void setUp(void)
{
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

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR040_sends_every_period);
    RUN_TEST(SWR040_invalid_input_is_sent_as_unknown);
    RUN_TEST(SWR036_reports_motion_every_period);
    RUN_TEST(SWR036_unreadable_speed_is_unknown_motion);
    failed = UNITY_END();
    return failed;
}

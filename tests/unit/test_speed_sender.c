/* 車速を送る SWC の単体テスト（SWR-040）。RTE を差し替え、1回の Step を 200 ms とみなす */
#include "Rte.h"
#include "unity.h"

#include "SpeedSender.c" /* NOLINT */

static VehicleSpeed_t Input;
static Std_ReturnType InputResult;
static VehicleSpeed_t Sent;
static uint32_t SendCount;

Std_ReturnType Rte_Read_SpeedSender_SpeedInput(VehicleSpeed_t *value)
{
    *value = Input;
    return InputResult;
}

Std_ReturnType Rte_Write_SpeedSender_SpeedOutput(VehicleSpeed_t value)
{
    Sent = value;
    SendCount++;
    return E_OK;
}

void setUp(void)
{
    Input = 0U;
    InputResult = E_OK;
    Sent = 0xFFU;
    SendCount = 0U;
}

void tearDown(void)
{
}

static void SWR040_sends_every_period(void)
{
    for (uint32_t i = 1U; i <= 5U; i++)
    {
        SpeedSender_Step(); /* 入力が変わらなくても送る */
        TEST_ASSERT_EQUAL_UINT32(i, SendCount);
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR040_sends_every_period);
    RUN_TEST(SWR040_invalid_input_is_sent_as_unknown);
    return UNITY_END();
}

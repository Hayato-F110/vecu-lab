/* 生成した RTE（ecu_a）の単体テスト（SWR-015）。決まりにない値を、CAN に送らない・SWC に渡さない */
#include "Bsw.h"
#include "Rte.h"
#include "unity.h"

#define KEY_INPUT (0U) /* config/system.yaml の、io につなぐ口の順 */

static uint32_t Transmits;

uint32_t Os_GetTick(void)
{
    return 0U;
}

Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload)
{
    (void)messageIndex;
    (void)payload;
    Transmits++;
    return E_OK;
}

static uint8_t Motion;

void BswM_SetVehicleMotion(uint8_t motion)
{
    Motion = motion;
}

void setUp(void)
{
    Transmits = 0U;
}

void tearDown(void)
{
}

static void SWR015_undefined_value_is_not_sent(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Send_KeyReceiver_UnlockRequest(2U));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_Write_SpeedSender_SpeedOutput(251U));
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Send_KeyReceiver_UnlockRequest(KEYREQUEST_UNLOCK));
    TEST_ASSERT_EQUAL_UINT32(1U, Transmits);
}

static void SWR015_undefined_key_operation_is_not_delivered(void)
{
    KeyRequest_t value = KEYREQUEST_NONE;

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnIo(KEY_INPUT, 2U));
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_KeyReceiver_KeyInput(&value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(KEY_INPUT, KEYREQUEST_UNLOCK));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_KeyReceiver_KeyInput(&value));
}

/* ecu_a の SWC は、CAN から何も受け取らない。どの番号で届いても断る */
static void SWR015_ecu_a_takes_nothing_from_can(void)
{
    const uint8_t unlock[8] = {KEYREQUEST_UNLOCK};
    KeyRequest_t value = KEYREQUEST_NONE;

    for (uint32_t i = 0U; i <= UINT8_MAX; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Rte_OnMessage((uint8_t)i, unlock));
    }
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_KeyReceiver_KeyInput(&value));
}

/* 決まりにない値も BSW へ渡す。ここで捨てると、BSW に前の「停車中」が残る */
static void SWR036_motion_reaches_bsw(void)
{
    static const uint8_t motions[] = {VEHICLEMOTION_STOPPED, 3U, VEHICLEMOTION_MOVING, VEHICLEMOTION_UNKNOWN};

    for (uint32_t i = 0U; i < sizeof(motions); i++)
    {
        Motion = 0xEEU;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Write_SpeedSender_VehicleMotion(motions[i]));
        TEST_ASSERT_EQUAL_UINT8(motions[i], Motion);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR015_undefined_value_is_not_sent);
    RUN_TEST(SWR015_undefined_key_operation_is_not_delivered);
    RUN_TEST(SWR015_ecu_a_takes_nothing_from_can);
    RUN_TEST(SWR036_motion_reaches_bsw);
    return UNITY_END();
}

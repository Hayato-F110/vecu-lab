/* SWC が知らせた車の状態を持つ部品の単体テスト（SWR-036） */
#include "BswM.h"
#include "unity.h"

#define FIRST_UNDEFINED (3U) /* 決まりにある値は 0〜2 */
#define VALUES (256U)        /* 1バイトで表せる値の数 */

static void SWR036_numbers_are_fixed(void);
static void SWR036_unknown_until_first_report(void);
static void SWR036_keeps_last_report(void);
static void SWR036_undefined_value_is_unknown(void);

void setUp(void)
{
    BswM_Init();
}

void tearDown(void)
{
}

/* 番号は、生成器が YAML の型 VehicleMotion と突き合わせる。0 は「分からない」（初期化を忘れても断る側） */
static void SWR036_numbers_are_fixed(void)
{
    TEST_ASSERT_EQUAL_UINT8(0U, BSWM_MOTION_UNKNOWN);
    TEST_ASSERT_EQUAL_UINT8(1U, BSWM_MOTION_MOVING);
    TEST_ASSERT_EQUAL_UINT8(2U, BSWM_MOTION_STOPPED);
}

static void SWR036_unknown_until_first_report(void)
{
    TEST_ASSERT_EQUAL_UINT8(BSWM_MOTION_UNKNOWN, BswM_GetVehicleMotion());
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    BswM_Init();
    TEST_ASSERT_EQUAL_UINT8(BSWM_MOTION_UNKNOWN, BswM_GetVehicleMotion());
}

static void SWR036_keeps_last_report(void)
{
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    TEST_ASSERT_EQUAL_UINT8(BSWM_MOTION_STOPPED, BswM_GetVehicleMotion());
    TEST_ASSERT_EQUAL_UINT8(BSWM_MOTION_STOPPED, BswM_GetVehicleMotion());
    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    TEST_ASSERT_EQUAL_UINT8(BSWM_MOTION_MOVING, BswM_GetVehicleMotion());
    BswM_SetVehicleMotion(BSWM_MOTION_UNKNOWN);
    TEST_ASSERT_EQUAL_UINT8(BSWM_MOTION_UNKNOWN, BswM_GetVehicleMotion());
}

/* 決まりにない値を「前のまま」にすると、壊れた知らせのあとも「停車中」が残る */
static void SWR036_undefined_value_is_unknown(void)
{
    uint32_t value;

    for (value = FIRST_UNDEFINED; value < VALUES; value++)
    {
        BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
        BswM_SetVehicleMotion((uint8_t)value);
        TEST_ASSERT_EQUAL_UINT8(BSWM_MOTION_UNKNOWN, BswM_GetVehicleMotion());
    }
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR036_numbers_are_fixed);
    RUN_TEST(SWR036_unknown_until_first_report);
    RUN_TEST(SWR036_keeps_last_report);
    RUN_TEST(SWR036_undefined_value_is_unknown);
    failed = UNITY_END();
    return failed;
}

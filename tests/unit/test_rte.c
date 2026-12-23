/* 生成した RTE（ecu_b）の単体テスト。CAN から届いた値を、SWC が読むまで */
#include "Bsw.h"
#include "Rte.h"
#include "unity.h"

#define UNLOCK_CMD (0U) /* config/system.yaml の messages の順 */

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    (void)ioIndex;
    (void)value;
    return E_OK;
}

void setUp(void)
{
}

void tearDown(void)
{
}

/* 問いは1回きりなので、2つの要求を CAN から続けて届けることはできない。RTE に直に入れて確かめる */
static void SWR002_request_is_not_erased_by_following_none(void)
{
    const uint8_t unlock[8] = {KEYREQUEST_UNLOCK};
    const uint8_t none[8] = {KEYREQUEST_NONE};
    KeyRequest_t value = KEYREQUEST_NONE;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, unlock));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnMessage(UNLOCK_CMD, none));
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_Receive_SmartUnlock_UnlockRequest(&value));
    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, value);
    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, Rte_Receive_SmartUnlock_UnlockRequest(&value));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR002_request_is_not_erased_by_following_none);
    return UNITY_END();
}

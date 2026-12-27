/* キー受付の SWC の単体テスト（SWR-001）。RTE の口を差し替える */
#include "Rte.h"
#include "Std_Types.h"
#include "unity.h"

static Std_ReturnType Result;
static KeyRequest_t Input;
static uint32_t Sent;

Std_ReturnType Rte_Receive_KeyReceiver_KeyInput(KeyRequest_t *value)
{
    *value = Input;
    return Result;
}

Std_ReturnType Rte_Send_KeyReceiver_UnlockRequest(KeyRequest_t value)
{
    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, value);
    Sent++;
    return E_OK;
}

void setUp(void)
{
    Sent = 0U;
}

void tearDown(void)
{
}

static void SWR001_unlock_operation_is_sent_once(void)
{
    Result = E_OK;
    Input = KEYREQUEST_UNLOCK;
    KeyReceiver_Step();
    TEST_ASSERT_EQUAL_UINT32(1U, Sent);
}

/* 「操作なし」は、RTE が渡してきても送らない */
static void SWR001_other_value_is_not_sent(void)
{
    Result = E_OK;
    Input = KEYREQUEST_NONE;
    KeyReceiver_Step();
    TEST_ASSERT_EQUAL_UINT32(0U, Sent);
}

/* 届いていないときは、値が UNLOCK に見えても送らない */
static void SWR001_nothing_received_is_not_sent(void)
{
    Result = E_NO_DATA;
    Input = KEYREQUEST_UNLOCK;
    KeyReceiver_Step();
    TEST_ASSERT_EQUAL_UINT32(0U, Sent);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR001_unlock_operation_is_sent_once);
    RUN_TEST(SWR001_other_value_is_not_sent);
    RUN_TEST(SWR001_nothing_received_is_not_sent);
    return UNITY_END();
}

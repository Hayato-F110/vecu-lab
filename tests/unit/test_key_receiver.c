/* キー受付の SWC の単体テスト（SWR-001）。RTE の口を差し替える */
#include "Rte.h"
#include "count.h"
#include "unity.h"

#define UNDEFINED_OPERATION (2U) /* 「解錠」の次の、決まっていない値 */

static void SWR001_unlock_operation_is_sent_once(void);
static void SWR001_other_value_is_not_sent(void);
static void SWR001_nothing_received_is_not_sent(void);

static Std_ReturnType ReadResult;
static KeyRequest_t Input;
static uint32_t Sent;

Std_ReturnType Rte_Receive_KeyReceiver_KeyInput(KeyRequest_t *value)
{
    TEST_ASSERT_NOT_NULL(value);
    *value = Input;
    return ReadResult;
}

Std_ReturnType Rte_Send_KeyReceiver_UnlockRequest(KeyRequest_t value)
{
    Std_ReturnType result;

    TEST_ASSERT_EQUAL_UINT8(KEYREQUEST_UNLOCK, value);
    Count_Up(&Sent);
    result = E_OK;
    return result;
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
    ReadResult = E_OK;
    Input = KEYREQUEST_UNLOCK;
    KeyReceiver_Step();
    TEST_ASSERT_EQUAL_UINT32(1U, Sent);
}

/* 「操作なし」と、決まっていない値は、RTE が渡してきても送らない */
static void SWR001_other_value_is_not_sent(void)
{
    ReadResult = E_OK;
    Input = KEYREQUEST_NONE;
    KeyReceiver_Step();
    Input = UNDEFINED_OPERATION;
    KeyReceiver_Step();
    Input = UINT8_MAX;
    KeyReceiver_Step();
    TEST_ASSERT_EQUAL_UINT32(0U, Sent);
}

/* 届いていないときは、値が UNLOCK に見えても送らない */
static void SWR001_nothing_received_is_not_sent(void)
{
    ReadResult = E_NO_DATA;
    Input = KEYREQUEST_UNLOCK;
    KeyReceiver_Step();
    TEST_ASSERT_EQUAL_UINT32(0U, Sent);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR001_unlock_operation_is_sent_once);
    RUN_TEST(SWR001_other_value_is_not_sent);
    RUN_TEST(SWR001_nothing_received_is_not_sent);
    failed = UNITY_END();
    return failed;
}

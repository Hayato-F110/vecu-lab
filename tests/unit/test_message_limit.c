/* メッセージの数が上限（BSW_MAX_MESSAGES）を超えた設定では、動き出さない。
 * 超えたまま動くと、カウンターと鍵の表の外を読み書きする。生成器も断るので、設定だけを差し替えて確かめる */
#include <string.h>

#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "Std_Types.h"
#include "count.h"
#include "unity.h"

#define TOO_MANY (9U)
#define FIRST_MESSAGE (0U)

static void constants_agree(void);
static void too_many_messages_stop_key_loading(void);
static void too_many_messages_stop_start(void);

const Bsw_EcuConfig Bsw_Ecu = {
    .name = "test", .tickMs = 10U, .holdLimitTicks = 20U, .messageCount = TOO_MANY};
/* 動き出さないので、2つ目からは読まれない（全部 0 のまま） */
const Bsw_MessageConfig Bsw_Messages[TOO_MANY] = {
    {.name = "Tx", .canId = 0x120U, .dataId = 0x0120U, .keyId = 1U, .payloadLength = 8U, .isTx = TRUE}};

static uint32_t Transmits;
static uint32_t Reads;

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    Std_ReturnType result;

    (void)canId;
    (void)data;
    (void)length;
    Count_Up(&Transmits);
    result = E_OK;
    return result;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;

    (void)messageIndex;
    (void)payload;
    result = E_OK;
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    (void)event;
    (void)source;
}

uint32_t Os_GetTick(void)
{
    uint32_t tick;

    tick = 0U;
    return tick;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    Std_ReturnType result;

    (void)blockId;
    TEST_ASSERT_NOT_NULL(value);
    *value = 0U;
    Count_Up(&Reads);
    result = E_OK;
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    Std_ReturnType result;

    (void)blockId;
    (void)value;
    result = E_OK;
    return result;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(key);
    (void)memset(key, keyId, CSM_KEY_LENGTH);
    Count_Up(&Reads);
    result = E_OK;
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Std_ReturnType result;

    (void)keyId;
    (void)key;
    result = E_OK;
    return result;
}

void setUp(void)
{
    Transmits = 0U;
    Reads = 0U;
}

void tearDown(void)
{
}

static void too_many_messages_stop_key_loading(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_Init());
    TEST_ASSERT_EQUAL_UINT32(0U, Reads); /* 1つも読まずにやめる */
}

static void too_many_messages_stop_start(void)
{
    static const uint8_t payload[8] = {1U};

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Init());
    TEST_ASSERT_EQUAL_UINT32(0U, Reads);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(FIRST_MESSAGE, payload));
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(BSW_MAX_MESSAGES + 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, TOO_MANY);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(too_many_messages_stop_key_loading);
    RUN_TEST(too_many_messages_stop_start);
    failed = UNITY_END();
    return failed;
}

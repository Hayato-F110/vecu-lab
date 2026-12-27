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
#include "unity.h"

#define TOO_MANY (BSW_MAX_MESSAGES + 1U)

const Bsw_EcuConfig Bsw_Ecu = {
    .name = "test", .tickMs = 10U, .holdLimitTicks = 200U / 10U, .messageCount = TOO_MANY};
/* 動き出さないので、2つ目からは読まれない（全部 0 のまま） */
const Bsw_MessageConfig Bsw_Messages[TOO_MANY] = {
    {.name = "Tx", .canId = 0x120U, .dataId = 0x0120U, .keyId = 1U, .payloadLength = 8U, .isTx = true}};

static uint32_t Transmits;
static uint32_t Reads;

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    (void)canId;
    (void)data;
    (void)length;
    Transmits++;
    return E_OK;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    (void)messageIndex;
    (void)payload;
    return E_OK;
}

void Dem_Report(const char *event, const char *source)
{
    (void)event;
    (void)source;
}

uint32_t Os_GetTick(void)
{
    return 0U;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    (void)blockId;
    *value = 0U;
    Reads++;
    return E_OK;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    (void)blockId;
    (void)value;
    return E_OK;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    (void)memset(key, keyId, CSM_KEY_LENGTH);
    Reads++;
    return E_OK;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    (void)keyId;
    (void)key;
    return E_OK;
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
    const uint8_t payload[8] = {1U};

    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Init());
    TEST_ASSERT_EQUAL_UINT32(0U, Reads);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(0U, payload));
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(too_many_messages_stop_key_loading);
    RUN_TEST(too_many_messages_stop_start);
    return UNITY_END();
}

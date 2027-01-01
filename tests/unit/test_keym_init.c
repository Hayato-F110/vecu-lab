/* 起動のとき、同じ値の鍵がないかの確かめの単体テスト（SWR-037）。
 * 新しい鍵を、持っている鍵の全部と比べること（SWR-030）も、鍵が3つ要るのでここで見る */
#include <string.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "KeyM.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "Std_Types.h"
#include "frame.h"
#include "unity.h"

#define KEYS (3U)
#define MESSAGES (4U)
#define UPDATE (2U) /* 鍵の更新のメッセージの、並びの番号 */
#define NOT_REPORTED (0xEEU)
/* 鍵の番号は、並びの番号と取り違えると分かるように、続きでない値にする。
 * UNLOCK_KEY は2回使う。同じ鍵を2つのメッセージで使うのは誤りではない */
#define UNLOCK_KEY (4U)
#define UPDATE_KEY (7U)
#define SPEED_KEY (9U)
#define NO_KEY (200U) /* 設定にない番号 */
#define OTHER_NO_KEY (201U)
#define KEY_FILL (0x11U)
#define FILL (0xA5) /* 書き換わっていないことを見る印 */
#define FIRST_COUNTER (1U)

#define MESSAGE(id, key)                                                                                     \
    {.name = "M", .canId = (id), .dataId = (id), .keyId = (key), .payloadLength = 8U, .isTx = TRUE}

static Std_ReturnType Start(void);
static void SWR037_different_keys_start(void);
static void SWR037_any_same_pair_stops_start(void);
static void SWR037_one_byte_difference_starts(void);
static void SWR037_unknown_key_is_not_equal(void);
static void SWR030_new_key_differs_from_all_other_keys(void);
static void SWR010_unknown_key_is_never_used(void);

static const uint8_t KeyIds[KEYS] = {UNLOCK_KEY, UPDATE_KEY, SPEED_KEY};
const Bsw_EcuConfig Bsw_Ecu = {
    .name = "test", .tickMs = 10U, .holdLimitTicks = 20U, .messageCount = MESSAGES};
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {MESSAGE(0x100U, UNLOCK_KEY),
                                                  MESSAGE(0x101U, UNLOCK_KEY),
                                                  {.name = "UPDATE",
                                                   .canId = 0x102U,
                                                   .dataId = 0x102U,
                                                   .keyId = UPDATE_KEY,
                                                   .role = BSW_ROLE_KEY_UPDATE,
                                                   .targetKeyId = UNLOCK_KEY},
                                                  MESSAGE(0x103U, SPEED_KEY)};

static uint8_t Keys[KEYS][CSM_KEY_LENGTH];
static uint8_t First;
static uint8_t Second;

uint32_t Os_GetTick(void)
{
    uint32_t tick;

    tick = 0U;
    return tick;
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    Std_ReturnType result;

    (void)canId;
    (void)data;
    (void)length;
    TEST_FAIL_MESSAGE("起動の確かめで送った");
    result = E_NOT_OK;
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
    result = E_NOT_OK;
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    (void)event;
    (void)source;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    Std_ReturnType result;

    (void)blockId;
    (void)value;
    result = E_NO_DATA;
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
    uint32_t i;
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(key);
    result = E_NOT_OK;
    for (i = 0U; i < KEYS; i++)
    {
        if (KeyIds[i] == keyId)
        {
            (void)memcpy(key, Keys[i], CSM_KEY_LENGTH);
            result = E_OK;
        }
        else
        {
            /* ほかの鍵 */
        }
    }
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Std_ReturnType result;

    (void)keyId;
    (void)key;
    result = E_NOT_OK;
    return result;
}

void setUp(void)
{
    uint32_t i;
    int fill; /* 鍵ごとに違う値 */

    for (i = 0U; i < KEYS; i++)
    {
        fill = (int)(KEY_FILL * (i + 1U));
        (void)memset(Keys[i], fill, CSM_KEY_LENGTH);
    }
    First = NOT_REPORTED;
    Second = NOT_REPORTED;
}

void tearDown(void)
{
}

static Std_ReturnType Start(void)
{
    Std_ReturnType result;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    result = KeyM_Init(&First, &Second);
    return result;
}

static void SWR037_different_keys_start(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Start());
    TEST_ASSERT_EQUAL_UINT8(NOT_REPORTED, First);
    TEST_ASSERT_EQUAL_UINT8(NOT_REPORTED, Second);
}

static void SWR037_any_same_pair_stops_start(void)
{
    uint32_t i;
    uint32_t j;

    for (i = 0U; i < KEYS; i++)
    {
        for (j = i + 1U; j < KEYS; j++)
        {
            setUp();
            (void)memcpy(Keys[j], Keys[i], CSM_KEY_LENGTH);
            TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Start());
            TEST_ASSERT_EQUAL_UINT8(KeyIds[i], First);
            TEST_ASSERT_EQUAL_UINT8(KeyIds[j], Second);
        }
    }
    setUp();
    TEST_ASSERT_EQUAL_UINT8(E_OK, Start());
}

/* 16 バイトの全部を見ている。1バイトでも違えば、同じ値ではない */
static void SWR037_one_byte_difference_starts(void)
{
    uint32_t i;

    for (i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        setUp();
        (void)memcpy(Keys[1], Keys[0], CSM_KEY_LENGTH);
        Keys[1][i] ^= 0x01U;
        TEST_ASSERT_EQUAL_UINT8(E_OK, Start());
    }
}

/* 持っていない鍵どうしを「同じ」と答えない（どちらの順でも） */
static void SWR037_unknown_key_is_not_equal(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_TRUE(Csm_AreKeysEqual(KeyIds[0], KeyIds[0]));
    TEST_ASSERT_FALSE(Csm_AreKeysEqual(KeyIds[0], NO_KEY));
    TEST_ASSERT_FALSE(Csm_AreKeysEqual(NO_KEY, KeyIds[0]));
    TEST_ASSERT_FALSE(Csm_AreKeysEqual(NO_KEY, OTHER_NO_KEY));
}

/* 新しい鍵は、替える鍵のほかの、どの鍵とも違う値にする。保存を必ず失敗させ、鍵は替えずに見る */
static void SWR030_new_key_differs_from_all_other_keys(void)
{
    static uint32_t i;
    static uint8_t payload[KEYM_UPDATE_LENGTH];
    static const Std_ReturnType expected[KEYS] = {E_OK, E_NOT_OK, E_NOT_OK};

    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
    payload[0] = UNLOCK_KEY;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Start());
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    for (i = 0U; i < KEYS; i++)
    {
        /* 替える鍵の今の値（0番目）は、道具が送り直したときに届くので、断らない */
        (void)memcpy(&payload[KEYM_KEY_AT], Keys[i], CSM_KEY_LENGTH);
        TEST_ASSERT_EQUAL_UINT8(expected[i], KeyM_OnUpdate(UPDATE, FIRST_COUNTER, payload));
        payload[KEYM_UPDATE_LENGTH - 1U] ^= 0x01U;
        TEST_ASSERT_EQUAL_UINT8(E_OK, KeyM_OnUpdate(UPDATE, FIRST_COUNTER, payload));
    }
    i = 0U;
    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
}

/* 読み込んでいない鍵の番号では、暗号化も復号も失敗し、出力に何も書かない。「同じ値」とも答えない */
static void SWR010_unknown_key_is_never_used(void)
{
    static const uint8_t zero[CSM_KEY_LENGTH] = {0};
    static uint8_t untouched[CSM_KEY_LENGTH];
    static uint8_t output[CSM_KEY_LENGTH];
    static uint8_t tag[CSM_TAG_LENGTH];
    Csm_AeadInput in;
    Csm_AeadOutput out;

    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    (void)memset(untouched, FILL, CSM_KEY_LENGTH);
    (void)memset(output, FILL, CSM_KEY_LENGTH);
    (void)memset(tag, FILL, CSM_TAG_LENGTH);
    in.nonce = zero;
    in.aad = zero;
    in.aadLength = CSM_KEY_LENGTH;
    in.input = zero;
    in.inputLength = CSM_KEY_LENGTH;
    in.tag = zero;
    out.data = output;
    out.tag = tag;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_AeadEncrypt(NO_KEY, in, out));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_AeadDecrypt(NO_KEY, in, output));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(untouched, output, sizeof(output));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(untouched, tag, sizeof(tag));
    TEST_ASSERT_FALSE(Csm_IsKeyEqual(NO_KEY, zero));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_KeyUpdate(NO_KEY, zero));
    explicit_bzero(untouched, CSM_KEY_LENGTH);
    explicit_bzero(output, CSM_KEY_LENGTH);
    explicit_bzero(tag, CSM_TAG_LENGTH);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR037_different_keys_start);
    RUN_TEST(SWR037_any_same_pair_stops_start);
    RUN_TEST(SWR037_one_byte_difference_starts);
    RUN_TEST(SWR037_unknown_key_is_not_equal);
    RUN_TEST(SWR030_new_key_differs_from_all_other_keys);
    RUN_TEST(SWR010_unknown_key_is_never_used);
    failed = UNITY_END();
    return failed;
}

/* 鍵の表の後始末の単体テスト（SWR-047）。鍵を読む所は代役で、渡された場所を控える */
#include <string.h>

#include "Bsw_Cfg.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "NvM.h"
#include "Std_Types.h"
#include "count.h"
#include "unity.h"

#define MESSAGE_COUNT (3U)
#define FIRST_KEY_ID (1U)
#define SECOND_KEY_ID (2U)
#define BROKEN_KEY_ID (3U)
#define FILLER (0xA5)

const Bsw_EcuConfig Bsw_Ecu = {.name = "test", .tickMs = 10U, .messageCount = MESSAGE_COUNT};
/* 鍵の番号だけを使う */
const Bsw_MessageConfig Bsw_Messages[MESSAGE_COUNT] = {
    {.name = "First", .canId = 0x120U, .dataId = 0x0120U, .keyId = FIRST_KEY_ID, .payloadLength = 8U},
    {.name = "Second", .canId = 0x121U, .dataId = 0x0121U, .keyId = SECOND_KEY_ID, .payloadLength = 8U},
    {.name = "Third", .canId = 0x122U, .dataId = 0x0122U, .keyId = BROKEN_KEY_ID, .payloadLength = 8U}};

static const uint8_t *Places[MESSAGE_COUNT]; /* 鍵を書いた場所 */
static uint32_t PlaceCount;
static bool LastKeyIsBroken;

static bool IsUsable(uint8_t keyId);
static void ExpectAllGone(void);
static void SWR047_keys_are_wiped_and_unusable(void);
static void SWR047_keys_are_wiped_after_failed_start(void);
static void SWR047_keys_can_be_loaded_again(void);

void setUp(void)
{
    PlaceCount = 0U;
    LastKeyIsBroken = false;
}

void tearDown(void)
{
    Csm_DeInit();
}

/* 壊れた鍵のときも、途中まで書いてから失敗する */
Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    bool broken;
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(key);
    TEST_ASSERT_LESS_THAN_UINT32(MESSAGE_COUNT, PlaceCount);
    (void)memset(key, FILLER, CSM_KEY_LENGTH);
    Places[PlaceCount] = key;
    Count_Up(&PlaceCount);
    broken = LastKeyIsBroken && (keyId == BROKEN_KEY_ID);
    result = E_OK;
    if (broken == true)
    {
        result = E_NOT_OK;
    }
    else
    {
        /* 読めた */
    }
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    (void)keyId;
    (void)key;
    return E_NOT_OK;
}

static bool IsUsable(uint8_t keyId)
{
    static uint8_t nonce[CSM_NONCE_LENGTH];
    static uint8_t data[1];
    static uint8_t tag[CSM_TAG_LENGTH];
    static Csm_AeadInput in;
    static Csm_AeadOutput out;
    Std_ReturnType result;
    bool usable;

    in.nonce = nonce;
    in.aad = nonce;
    in.aadLength = CSM_NONCE_LENGTH;
    in.input = data;
    in.inputLength = 1U;
    out.data = data;
    out.tag = tag;
    result = Csm_AeadEncrypt(keyId, in, out);
    usable = (result == E_OK);
    return usable;
}

static void ExpectAllGone(void)
{
    uint32_t i;

    TEST_ASSERT_EQUAL_UINT32(MESSAGE_COUNT, PlaceCount);
    for (i = 0U; i < MESSAGE_COUNT; i++)
    {
        TEST_ASSERT_EACH_EQUAL_UINT8(0U, Places[i], CSM_KEY_LENGTH);
    }
    TEST_ASSERT_FALSE(IsUsable(FIRST_KEY_ID));
    TEST_ASSERT_FALSE(IsUsable(SECOND_KEY_ID));
    TEST_ASSERT_FALSE(IsUsable(BROKEN_KEY_ID));
}

static void SWR047_keys_are_wiped_and_unusable(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EACH_EQUAL_UINT8(FILLER, Places[0], CSM_KEY_LENGTH); /* 控えた場所が、本当に鍵の表か */
    TEST_ASSERT_TRUE(IsUsable(FIRST_KEY_ID));
    TEST_ASSERT_TRUE(IsUsable(BROKEN_KEY_ID));
    Csm_DeInit();
    ExpectAllGone();
}

static void SWR047_keys_are_wiped_after_failed_start(void)
{
    LastKeyIsBroken = true;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_Init());
    TEST_ASSERT_TRUE(IsUsable(FIRST_KEY_ID));
    Csm_DeInit();
    ExpectAllGone();
}

/* 消したあとに、もう一度準備すれば使える */
static void SWR047_keys_can_be_loaded_again(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    Csm_DeInit();
    PlaceCount = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_TRUE(IsUsable(SECOND_KEY_ID));
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR047_keys_are_wiped_and_unusable);
    RUN_TEST(SWR047_keys_are_wiped_after_failed_start);
    RUN_TEST(SWR047_keys_can_be_loaded_again);
    failed = UNITY_END();
    return failed;
}

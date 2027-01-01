/* 鍵の表の後始末の単体テスト（SWR-047）。鍵を読む所は代役で、渡された場所を控える */
#include <string.h>

#include "Bsw_Cfg.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "NvM.h"
#include "Std_Types.h"
#include "count.h"
#include "csm_use.h"
#include "unity.h"

#define MESSAGE_COUNT (3U)
#define FIRST_KEY_ID (1U)
#define SECOND_KEY_ID (2U)
#define BROKEN_KEY_ID (3U)
#define FILLER (0xA5)

static void ExpectAllGone(void);
static void SWR047_keys_are_wiped_and_unusable(void);
static void SWR047_keys_are_wiped_after_failed_start(void);
static void SWR047_keys_can_be_loaded_again(void);

const Bsw_EcuConfig Bsw_Ecu = {.name = "test", .messageCount = MESSAGE_COUNT};
/* 鍵の番号だけを使う */
const Bsw_MessageConfig Bsw_Messages[MESSAGE_COUNT] = {{.name = "First", .keyId = FIRST_KEY_ID},
                                                       {.name = "Second", .keyId = SECOND_KEY_ID},
                                                       {.name = "Third", .keyId = BROKEN_KEY_ID}};

static const uint8_t *Places[MESSAGE_COUNT]; /* 鍵を書いた場所 */
static uint32_t PlaceCount;
static uint8_t LastKeyIsBroken;

void setUp(void)
{
    PlaceCount = 0U;
    LastKeyIsBroken = FALSE;
}

void tearDown(void)
{
    Csm_DeInit();
}

/* 壊れた鍵のときも、途中まで書いてから失敗する */
Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    uint8_t broken;
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(key);
    TEST_ASSERT_LESS_THAN_UINT32(MESSAGE_COUNT, PlaceCount);
    (void)memset(key, FILLER, CSM_KEY_LENGTH);
    Places[PlaceCount] = key;
    Count_Up(&PlaceCount);
    if ((LastKeyIsBroken == TRUE) && (keyId == BROKEN_KEY_ID))
    {
        broken = TRUE;
    }
    else
    {
        broken = FALSE;
    }
    result = E_OK;
    if (broken == TRUE)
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
    Std_ReturnType result;

    (void)keyId;
    (void)key;
    result = E_NOT_OK;
    return result;
}

static void ExpectAllGone(void)
{
    uint32_t i;

    TEST_ASSERT_EQUAL_UINT32(MESSAGE_COUNT, PlaceCount);
    for (i = 0U; i < MESSAGE_COUNT; i++)
    {
        TEST_ASSERT_EACH_EQUAL_UINT8(0U, Places[i], CSM_KEY_LENGTH);
    }
    TEST_ASSERT_FALSE(CsmUse_IsUsable(FIRST_KEY_ID));
    TEST_ASSERT_FALSE(CsmUse_IsUsable(SECOND_KEY_ID));
    TEST_ASSERT_FALSE(CsmUse_IsUsable(BROKEN_KEY_ID));
}

static void SWR047_keys_are_wiped_and_unusable(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EACH_EQUAL_UINT8(FILLER, Places[0], CSM_KEY_LENGTH); /* 控えた場所が、本当に鍵の表か */
    TEST_ASSERT_TRUE(CsmUse_IsUsable(FIRST_KEY_ID));
    TEST_ASSERT_TRUE(CsmUse_IsUsable(BROKEN_KEY_ID));
    Csm_DeInit();
    ExpectAllGone();
}

static void SWR047_keys_are_wiped_after_failed_start(void)
{
    LastKeyIsBroken = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_Init());
    TEST_ASSERT_TRUE(CsmUse_IsUsable(FIRST_KEY_ID));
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
    TEST_ASSERT_TRUE(CsmUse_IsUsable(SECOND_KEY_ID));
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

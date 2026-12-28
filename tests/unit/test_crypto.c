/* 暗号ドライバーの単体テスト。復号に失敗した出力を残さないこと（SWR-010） */
#include <string.h>

#include "Crypto.h"
#include "unity.h"

#define SHORT_LENGTH (8U)
#define LONG_LENGTH (24U) /* 鍵の更新の中身の長さ */
#define FILLED (0xAAU)

static uint8_t Key[CSM_KEY_LENGTH];
static uint8_t Nonce[CSM_NONCE_LENGTH];
static uint8_t Plain[LONG_LENGTH];
static uint8_t Cipher[LONG_LENGTH];
static uint8_t Tag[CSM_TAG_LENGTH];
static uint8_t Output[LONG_LENGTH + 1U];
static Csm_AeadInput Input; /* 復号の入力。Seal が作る */
static bool LeavesGarbage;  /* 失敗した復号が、出力に何かを残す */

/* wolfSSL の復号を、失敗して中身を残すものに替える（リンカーの --wrap で差し替える）。
 * 資料では、失敗した出力の中身は決まっていない。今の版は 0 で消すので、本物だけでは、消す処理を確かめられない */
int __real_wc_AesGcmDecrypt(void *aes, uint8_t *output, const uint8_t *input, uint32_t length, const uint8_t *nonce,
                            uint32_t nonceLength, const uint8_t *tag, uint32_t tagLength, const uint8_t *aad,
                            uint32_t aadLength);
int __wrap_wc_AesGcmDecrypt(void *aes, uint8_t *output, const uint8_t *input, uint32_t length, const uint8_t *nonce,
                            uint32_t nonceLength, const uint8_t *tag, uint32_t tagLength, const uint8_t *aad,
                            uint32_t aadLength);

static void Seal(uint32_t length);
static void CheckCleared(uint32_t length);
static void SWR010_failed_decrypt_clears_output(void);
static void SWR010_garbage_of_failed_decrypt_is_cleared(void);
static void SWR010_missing_key_clears_output(void);
static void SWR010_nothing_to_clear(void);
static void SWR010_valid_decrypt_keeps_plaintext(void);

void setUp(void)
{
    (void)memset(Key, 0x11, sizeof(Key));
    (void)memset(Nonce, 0x22, sizeof(Nonce));
    (void)memset(Plain, 0x33, sizeof(Plain));
    (void)memset(Output, (int)FILLED, sizeof(Output));
    LeavesGarbage = false;
}

void tearDown(void)
{
}

int __wrap_wc_AesGcmDecrypt(void *aes, uint8_t *output, const uint8_t *input, uint32_t length, const uint8_t *nonce,
                            uint32_t nonceLength, const uint8_t *tag, uint32_t tagLength, const uint8_t *aad,
                            uint32_t aadLength)
{
    int error;

    error = __real_wc_AesGcmDecrypt(aes, output, input, length, nonce, nonceLength, tag, tagLength, aad, aadLength);
    if (LeavesGarbage == true)
    {
        (void)memset(output, 0x5A, length);
    }
    else
    {
        /* 本物の結果のまま */
    }
    return error;
}

/* 正しい暗号文と認証タグを作り、復号の入力にする */
static void Seal(uint32_t length)
{
    Csm_AeadOutput sealed;

    Input.nonce = Nonce;
    Input.aad = NULL;
    Input.aadLength = 0U;
    Input.input = Plain;
    Input.inputLength = length;
    Input.tag = NULL;
    sealed.data = Cipher;
    sealed.tag = Tag;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Crypto_Encrypt(Key, Input, sealed));
    Input.input = Cipher;
    Input.tag = Tag;
}

/* 先頭の length バイトだけが 0。その先には触らない */
static void CheckCleared(uint32_t length)
{
    TEST_ASSERT_EACH_EQUAL_UINT8(0U, Output, length);
    TEST_ASSERT_EQUAL_UINT8(FILLED, Output[length]);
}

static void SWR010_failed_decrypt_clears_output(void)
{
    static const uint32_t lengths[] = {SHORT_LENGTH, LONG_LENGTH};
    uint32_t i;

    for (i = 0U; i < (sizeof(lengths) / sizeof(lengths[0])); i++)
    {
        setUp();
        Seal(lengths[i]);
        Tag[0] ^= 1U;
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Crypto_Decrypt(Key, Input, Output));
        CheckCleared(lengths[i]);
    }
}

static void SWR010_garbage_of_failed_decrypt_is_cleared(void)
{
    Seal(LONG_LENGTH);
    Tag[0] ^= 1U;
    LeavesGarbage = true;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Crypto_Decrypt(Key, Input, Output));
    CheckCleared(LONG_LENGTH);
}

static void SWR010_missing_key_clears_output(void)
{
    Seal(SHORT_LENGTH);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Crypto_Decrypt(NULL, Input, Output));
    CheckCleared(SHORT_LENGTH);
}

static void SWR010_nothing_to_clear(void)
{
    Seal(SHORT_LENGTH);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Crypto_Decrypt(Key, Input, NULL));
    Input.inputLength = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Crypto_Decrypt(NULL, Input, Output));
    TEST_ASSERT_EQUAL_UINT8(FILLED, Output[0]);
}

static void SWR010_valid_decrypt_keeps_plaintext(void)
{
    Seal(LONG_LENGTH);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Crypto_Decrypt(Key, Input, Output));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(Plain, Output, LONG_LENGTH);
    TEST_ASSERT_EQUAL_UINT8(FILLED, Output[LONG_LENGTH]);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR010_failed_decrypt_clears_output);
    RUN_TEST(SWR010_garbage_of_failed_decrypt_is_cleared);
    RUN_TEST(SWR010_missing_key_clears_output);
    RUN_TEST(SWR010_nothing_to_clear);
    RUN_TEST(SWR010_valid_decrypt_keeps_plaintext);
    failed = UNITY_END();
    return failed;
}

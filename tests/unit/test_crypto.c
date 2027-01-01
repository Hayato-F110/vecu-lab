/* 暗号ドライバーの単体テスト。復号に失敗した出力を残さないこと（SWR-010） */
#include <string.h>

#include "Crypto.h"
#include "unity.h"

#define SHORT_LENGTH (8U)
#define LONG_LENGTH (24U) /* 鍵の更新の中身の長さ */
#define KEY_BYTE (0x11U)
#define NONCE_BYTE (0x22U)
#define PLAIN_BYTE (0x33U)
#define FILLED (0xAAU) /* 復号の前に、出力を埋めておく値 */
#define LENGTHS (2U)
#define KEY_SIZE (16U)
#define NONCE_SIZE (12U)
#define PLAIN_SIZE (24U)
#define OUTPUT_SIZE (25U)

static void constants_agree(void);
static void Seal(uint32_t length);
static void CheckCleared(uint32_t length);
static void SWR010_failed_decrypt_clears_output(void);
static void SWR010_refused_decrypt_clears_output(void);
static void SWR010_missing_key_clears_output(void);
static void SWR010_nothing_to_clear(void);
static void SWR010_valid_decrypt_keeps_plaintext(void);

static uint8_t Key[CSM_KEY_LENGTH];
static uint8_t Nonce[CSM_NONCE_LENGTH];
static uint8_t Plain[LONG_LENGTH];
static uint8_t Cipher[LONG_LENGTH];
static uint8_t Tag[CSM_TAG_LENGTH];
static uint8_t Output[LONG_LENGTH + 1U];
static Csm_AeadInput Input; /* 復号の入力。Seal が作る */

void setUp(void)
{
    (void)memset(Key, KEY_BYTE, KEY_SIZE);
    (void)memset(Nonce, NONCE_BYTE, NONCE_SIZE);
    (void)memset(Plain, PLAIN_BYTE, PLAIN_SIZE);
    (void)memset(Output, FILLED, OUTPUT_SIZE);
}

void tearDown(void)
{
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
    static const uint32_t lengths[LENGTHS] = {SHORT_LENGTH, LONG_LENGTH};
    uint32_t i;

    for (i = 0U; i < LENGTHS; i++)
    {
        setUp();
        Seal(lengths[i]);
        Tag[0] ^= 1U;
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Crypto_Decrypt(Key, Input, Output));
        CheckCleared(lengths[i]);
    }
}

/* 確かめる前に断られたとき、wolfSSL は出力に触らない。前の中身が残らないこと */
static void SWR010_refused_decrypt_clears_output(void)
{
    Seal(LONG_LENGTH);
    Input.tag = NULL;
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

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(sizeof(Key));
    TEST_ASSERT_EQUAL_UINT64(expected, KEY_SIZE);
    expected = (uint64_t)(sizeof(Nonce));
    TEST_ASSERT_EQUAL_UINT64(expected, NONCE_SIZE);
    expected = (uint64_t)(sizeof(Plain));
    TEST_ASSERT_EQUAL_UINT64(expected, PLAIN_SIZE);
    expected = (uint64_t)(sizeof(Output));
    TEST_ASSERT_EQUAL_UINT64(expected, OUTPUT_SIZE);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR010_failed_decrypt_clears_output);
    RUN_TEST(SWR010_refused_decrypt_clears_output);
    RUN_TEST(SWR010_missing_key_clears_output);
    RUN_TEST(SWR010_nothing_to_clear);
    RUN_TEST(SWR010_valid_decrypt_keeps_plaintext);
    failed = UNITY_END();
    return failed;
}

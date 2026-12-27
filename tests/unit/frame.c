/* frame.h の中身。ECU の組み立て（SecPdu_Bind.c）は使わず、仕様の表から書く。
 * 同じ部品で作ると、組み立ての誤りをテストが見つけられない */
#include "frame.h"
#include "Crypto.h"
#include "Csm_Types.h"
#include "Std_Types.h"

#include <string.h>

#include "unity.h"

/* フレーム：カウンター（大きい桁から）、中身、認証タグ */
#define FRAME_COUNTER_LENGTH (8U)
#define FRAME_CHALLENGE_LENGTH (8U)
/* nonce（1回だけ使う番号）：メッセージの番号 2、0 が 2、カウンター 8 */
#define FRAME_NONCE_COUNTER (4U)
/* AAD（暗号化しないが、改ざんを見つける部分）：CAN ID 4、メッセージの番号 2、あれば問い 8 */
#define FRAME_AAD_BASE (6U)
#define FRAME_BITS_PER_BYTE (8U)

typedef struct
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[FRAME_AAD_BASE + FRAME_CHALLENGE_LENGTH];
    uint32_t aadLength;
} Frame_Binding;

/* このテストでは、CAN ID とメッセージの番号に同じ値を使う */
static Frame_Binding Frame_Bind(uint32_t id, const uint8_t *frame, const uint8_t *challenge)
{
    const uint8_t high = (uint8_t)(id >> FRAME_BITS_PER_BYTE);
    const uint8_t low = (uint8_t)id;
    Frame_Binding bind = {
        .nonce = {high, low}, .aad = {0U, 0U, high, low, high, low}, .aadLength = FRAME_AAD_BASE};

    (void)memcpy(&bind.nonce[FRAME_NONCE_COUNTER], frame, FRAME_COUNTER_LENGTH);
    if (challenge != NULL)
    {
        (void)memcpy(&bind.aad[FRAME_AAD_BASE], challenge, FRAME_CHALLENGE_LENGTH);
        bind.aadLength += FRAME_CHALLENGE_LENGTH;
    }
    else
    {
        /* 問いを使わないメッセージ */
    }
    return bind;
}

/* カウンターが counter のフレームを作る。challenge が NULL なら、問いを入れない */
void Frame_Make(uint8_t *frame, uint32_t id, uint64_t counter, const uint8_t *key, const uint8_t *payload,
                uint32_t length, const uint8_t *challenge)
{
    const Csm_AeadOutput out = {.data = &frame[FRAME_COUNTER_LENGTH],
                                .tag = &frame[FRAME_COUNTER_LENGTH + length]};

    for (uint32_t i = 0U; i < FRAME_COUNTER_LENGTH; i++)
    {
        frame[FRAME_COUNTER_LENGTH - 1U - i] = (uint8_t)(counter >> (FRAME_BITS_PER_BYTE * i));
    }

    const Frame_Binding bind = Frame_Bind(id, frame, challenge);
    const Csm_AeadInput in = {.nonce = bind.nonce,
                              .aad = bind.aad,
                              .aadLength = bind.aadLength,
                              .input = payload,
                              .inputLength = length};

    TEST_ASSERT_EQUAL_UINT8(E_OK, Crypto_Encrypt(key, in, out));
}

/* ECU が送った、問いを使わないフレームを読む。認証に通らなければ E_NOT_OK */
Std_ReturnType Frame_Read(const uint8_t *frame, uint32_t id, const uint8_t *key, uint8_t *payload,
                          uint32_t length)
{
    const Frame_Binding bind = Frame_Bind(id, frame, NULL);
    const Csm_AeadInput in = {.nonce = bind.nonce,
                              .aad = bind.aad,
                              .aadLength = bind.aadLength,
                              .input = &frame[FRAME_COUNTER_LENGTH],
                              .inputLength = length,
                              .tag = &frame[FRAME_COUNTER_LENGTH + length]};

    return Crypto_Decrypt(key, in, payload);
}

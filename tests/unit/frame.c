/* frame.h の中身。ECU の組み立て（SecPdu_Bind.c）は使わず、仕様の表から書く。
 * 同じ部品で作ると、組み立ての誤りをテストが見つけられない */
#include "frame.h"

#include <stddef.h>
#include <string.h>

#include "Crypto.h"
#include "Csm_Types.h"
#include "unity.h"

/* フレーム：カウンター（大きい桁から）、中身、認証タグ */
#define FRAME_COUNTER_LENGTH (8U)
#define FRAME_CHALLENGE_LENGTH (8U)
/* nonce（1回だけ使う番号）：メッセージの番号 2、0 が 2、カウンター 8 */
#define FRAME_NONCE_COUNTER (4U)
/* AAD（暗号化しないが、改ざんを見つける部分）：CAN ID 4、メッセージの番号 2、あれば問い 8 */
#define FRAME_AAD_BASE (6U)
#define FRAME_AAD_MAX (14U)
#define FRAME_BITS_PER_BYTE (8U)

#define FRAME_BINDING_SIZE (28U)

_Static_assert(FRAME_AAD_MAX == (FRAME_AAD_BASE + FRAME_CHALLENGE_LENGTH), "FRAME_AAD_MAX の値");

typedef struct
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[FRAME_AAD_MAX];
    uint16_t aadLength;
} Frame_Binding;
_Static_assert(FRAME_BINDING_SIZE == (sizeof(Frame_Binding)), "FRAME_BINDING_SIZE の値");

static Frame_Binding Frame_Bind(const uint8_t *frame, uint32_t id, const uint8_t *challenge);

/* このテストでは、CAN ID とメッセージの番号に同じ値を使う */
static Frame_Binding Frame_Bind(const uint8_t *frame, uint32_t id, const uint8_t *challenge)
{
    static Frame_Binding bind;
    uint8_t high;
    uint8_t low;

    TEST_ASSERT_NOT_NULL(frame);
    high = (uint8_t)(id >> FRAME_BITS_PER_BYTE);
    low = (uint8_t)id;
    (void)memset(&bind, 0, FRAME_BINDING_SIZE);
    bind.nonce[0] = high;
    bind.nonce[1] = low;
    (void)memcpy(&bind.nonce[FRAME_NONCE_COUNTER], frame, FRAME_COUNTER_LENGTH);
    bind.aad[2] = high;
    bind.aad[3] = low;
    bind.aad[4] = high;
    bind.aad[5] = low;
    bind.aadLength = FRAME_AAD_BASE;
    if (challenge != NULL)
    {
        (void)memcpy(&bind.aad[FRAME_AAD_BASE], challenge, FRAME_CHALLENGE_LENGTH);
        bind.aadLength = FRAME_AAD_MAX;
    }
    else
    {
        /* 問いを使わないメッセージ */
    }
    return bind;
}

void Frame_Make(uint8_t *frame, const uint8_t *key, Frame_Message message)
{
    static Frame_Binding bind;
    Csm_AeadInput in;
    Csm_AeadOutput out;
    uint32_t i;

    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_NOT_NULL(key);
    for (i = 0U; i < FRAME_COUNTER_LENGTH; i++)
    {
        frame[FRAME_COUNTER_LENGTH - 1U - i] = (uint8_t)(message.counter >> (FRAME_BITS_PER_BYTE * i));
    }
    bind = Frame_Bind(frame, message.id, message.challenge);
    in.nonce = bind.nonce;
    in.aad = bind.aad;
    in.aadLength = bind.aadLength;
    in.input = message.payload;
    in.inputLength = message.length;
    in.tag = NULL;
    out.data = &frame[FRAME_COUNTER_LENGTH];
    out.tag = &frame[FRAME_COUNTER_LENGTH + message.length];
    TEST_ASSERT_EQUAL_UINT8(E_OK, Crypto_Encrypt(key, in, out));
}

Std_ReturnType Frame_Read(const uint8_t *frame, const uint8_t *key, Frame_Reading reading)
{
    static Frame_Binding bind;
    Std_ReturnType result;
    Csm_AeadInput in;

    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_NOT_NULL(key);
    bind = Frame_Bind(frame, reading.id, NULL);
    in.nonce = bind.nonce;
    in.aad = bind.aad;
    in.aadLength = bind.aadLength;
    in.input = &frame[FRAME_COUNTER_LENGTH];
    in.inputLength = reading.length;
    in.tag = &frame[FRAME_COUNTER_LENGTH + reading.length];
    result = Crypto_Decrypt(key, in, reading.payload);
    return result;
}

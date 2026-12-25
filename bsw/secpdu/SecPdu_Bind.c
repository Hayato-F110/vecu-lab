/* 認証の計算へ渡す値（nonce と AAD）を作る。並びは SecPdu_Bind.h */
#include "SecPdu_Bind.h"

#include <string.h>

/* nonce の終わりの 8 バイトがカウンター */
#define NONCE_COUNTER_AT (CSM_NONCE_LENGTH - SECPDU_COUNTER_LENGTH)

void SecPdu_PutBigEndian(uint8_t *out, uint64_t value, uint8_t length)
{
    uint64_t rest = value;

    for (uint8_t i = length; i > 0U; i--)
    {
        out[i - 1U] = (uint8_t)(rest & BYTE_MASK);
        rest >>= BITS_PER_BYTE;
    }
}

void SecPdu_Bind(const Bsw_MessageConfig *message, const SecPdu_Freshness *fresh, SecPdu_Binding *out)
{
    (void)memset(out->nonce, 0, sizeof(out->nonce)); /* data_id とカウンターの間は 0 */
    SecPdu_PutBigEndian(&out->nonce[0], message->dataId, SECPDU_DATA_ID_LENGTH);
    SecPdu_PutBigEndian(&out->nonce[NONCE_COUNTER_AT], fresh->counter, SECPDU_COUNTER_LENGTH);
    SecPdu_PutBigEndian(&out->aad[0], message->canId, SECPDU_CAN_ID_LENGTH);
    SecPdu_PutBigEndian(&out->aad[SECPDU_CAN_ID_LENGTH], message->dataId, SECPDU_DATA_ID_LENGTH);
    out->aadLength = SECPDU_AAD_BASE_LENGTH;
    if (fresh->challenge != NULL)
    {
        (void)memcpy(&out->aad[SECPDU_AAD_BASE_LENGTH], fresh->challenge, CHALLENGE_LENGTH);
        out->aadLength = SECPDU_AAD_MAX_LENGTH;
    }
    else
    {
        /* 問いを使わないメッセージ */
    }
}

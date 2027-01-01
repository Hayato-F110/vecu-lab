/* 認証の計算へ渡す値（nonce と AAD）を作る。並びは SecPdu_Bind.h。使い終わった中身を消す関数も、ここに置く */
#include "SecPdu_Bind.h"

#include <stddef.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "SecPdu.h"

/* nonce の終わりの 8 バイトがカウンター */
#define NONCE_COUNTER_AT (4U)
_Static_assert(NONCE_COUNTER_AT == (CSM_NONCE_LENGTH - SECPDU_COUNTER_LENGTH), "カウンターの位置");

void SecPdu_PutBigEndian(uint8_t *out, uint64_t value, uint8_t length)
{
    uint8_t i;
    uint64_t rest;

    if (out != NULL)
    {
        rest = value;
        for (i = 0U; i < length; i++)
        {
            out[length - 1U - i] = (uint8_t)(rest & BYTE_MASK);
            rest >>= BITS_PER_BYTE;
        }
    }
    else
    {
        /* 書く所がない */
    }
}

/* 使い終わった中身を消す（新しい鍵が入ることがある）。
 * volatile がないと、この処理ごと最適化で消されうる（CERT C MSC06-C） */
void SecPdu_Wipe(uint8_t *data, uint32_t length)
{
    uint32_t i;
    volatile uint8_t *bytes;

    if (data != NULL)
    {
        bytes = data;
        for (i = 0U; i < length; i++)
        {
            bytes[i] = 0U;
        }
    }
    else
    {
        /* 消すものがない */
    }
}

void SecPdu_Bind(uint8_t messageIndex, SecPdu_Freshness fresh, SecPdu_Binding *out)
{
    const Bsw_MessageConfig *message;
    uint8_t i;

    message = &Bsw_Messages[messageIndex];
    if (out != NULL)
    {
        for (i = 0U; i < CSM_NONCE_LENGTH; i++)
        {
            out->nonce[i] = 0U; /* data_id とカウンターの間は 0 */
        }
        SecPdu_PutBigEndian(out->nonce, message->dataId, SECPDU_DATA_ID_LENGTH);
        SecPdu_PutBigEndian(&out->nonce[NONCE_COUNTER_AT], fresh.counter, SECPDU_COUNTER_LENGTH);
        SecPdu_PutBigEndian(out->aad, message->canId, SECPDU_CAN_ID_LENGTH);
        SecPdu_PutBigEndian(&out->aad[SECPDU_CAN_ID_LENGTH], message->dataId, SECPDU_DATA_ID_LENGTH);
        out->aadLength = SECPDU_AAD_BASE_LENGTH;
        if (fresh.challenge != NULL)
        {
            (void)memcpy(&out->aad[SECPDU_AAD_BASE_LENGTH], fresh.challenge, CHALLENGE_LENGTH);
            out->aadLength = SECPDU_AAD_MAX_LENGTH;
        }
        else
        {
            /* 問いを使わないメッセージ */
        }
    }
    else
    {
        /* 書く所がない */
    }
}

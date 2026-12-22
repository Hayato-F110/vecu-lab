/* 守られた CAN フレームの組み立てと確かめ（SWR-010〜SWR-015）。
 * フレーム：[カウンター 8（ビッグエンディアン）][暗号文 n][認証タグ 16]
 * nonce   ：[data_id 2][0 0][カウンター 8]。メッセージごと・送るごとに必ず違う値になる
 * AAD     ：[can_id 4][data_id 2]。別の CAN ID に付け替えたフレームを断るため
 */
#include <string.h>

#include "Bsw.h"

#define AAD_LENGTH (6U)
/* 送り手は、カウンターをまとめて予約して保存する。急に止まっても、使った値へ戻らない */
#define COUNTER_RESERVE (1024U)

static uint64_t Counter[BSW_MAX_MESSAGES];    /* 送り手：最後に使った値、受け手：最後に受け入れた値 */
static uint64_t ReservedTo[BSW_MAX_MESSAGES]; /* 送り手だけ：保存ずみの予約の上限 */
static bool Initialized = false;

static void PutBigEndian(uint8_t *out, uint64_t value, uint8_t length)
{
    uint64_t rest = value;

    for (uint8_t i = length; i > 0U; i--)
    {
        out[i - 1U] = (uint8_t)(rest & 0xFFU);
        rest >>= 8U;
    }
}

static uint64_t GetCounter(const uint8_t *data)
{
    uint64_t value = 0U;

    for (uint8_t i = 0U; i < SECPDU_COUNTER_LENGTH; i++)
    {
        value = (value << 8U) | data[i];
    }
    return value;
}

static void BuildNonceAndAad(const Bsw_MessageConfig *message, uint64_t counter, uint8_t *nonce, uint8_t *aad)
{
    PutBigEndian(&nonce[0], message->dataId, 2U);
    nonce[2] = 0U;
    nonce[3] = 0U;
    PutBigEndian(&nonce[4], counter, SECPDU_COUNTER_LENGTH);
    PutBigEndian(&aad[0], message->canId, 4U);
    PutBigEndian(&aad[4], message->dataId, 2U);
}

Std_ReturnType SecPdu_Init(void)
{
    Std_ReturnType result = E_OK;

    Initialized = false;
    if (Bsw_MessageCount > BSW_MAX_MESSAGES)
    {
        result = E_NOT_OK;
    }
    for (uint8_t i = 0U; (i < Bsw_MessageCount) && (result == E_OK); i++)
    {
        uint64_t stored = 0U;
        const Std_ReturnType read = NvM_ReadCounter(Bsw_Messages[i].dataId, &stored);

        if (read == E_NOT_OK)
        {
            /* 壊れた値で動くと、再送を受け入れたり nonce を使い回したりする。動かさない */
            Dem_Report("NVM_COUNTER_INVALID", Bsw_Messages[i].name);
            result = E_NOT_OK;
        }
        else
        {
            Counter[i] = stored;
            ReservedTo[i] = stored;
        }
    }
    Initialized = (result == E_OK);
    return result;
}

Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result = E_NOT_OK;

    if (Initialized && (messageIndex < Bsw_MessageCount) && Bsw_Messages[messageIndex].isTx)
    {
        const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
        const uint64_t current = Counter[messageIndex];

        result = E_OK;
        if (current > (UINT64_MAX - COUNTER_RESERVE))
        {
            Dem_Report("COUNTER_EXHAUSTED", message->name);
            result = E_NOT_OK;
        }
        else if (current >= ReservedTo[messageIndex])
        {
            /* 保存が先、送信があと。逆だと、保存の前に止まったとき同じ nonce を使う */
            result = NvM_WriteCounter(message->dataId, current + COUNTER_RESERVE);
            if (result == E_OK)
            {
                ReservedTo[messageIndex] = current + COUNTER_RESERVE;
            }
            else
            {
                Dem_Report("NVM_WRITE_FAILED", message->name);
            }
        }
        else
        {
            /* 予約の範囲の中。保存は要らない */
        }

        if (result == E_OK)
        {
            uint8_t frame[SECPDU_MAX_FRAME] = {0};
            uint8_t nonce[CSM_NONCE_LENGTH];
            uint8_t aad[AAD_LENGTH];
            const uint64_t next = current + 1U;
            const Csm_AeadInput in = {.nonce = nonce,
                                      .aad = aad,
                                      .aadLength = AAD_LENGTH,
                                      .input = payload,
                                      .inputLength = message->payloadLength};

            Counter[messageIndex] = next; /* 送信に失敗しても、同じ値は二度と使わない */
            BuildNonceAndAad(message, next, nonce, aad);
            PutBigEndian(frame, next, SECPDU_COUNTER_LENGTH);
            result = Csm_AeadEncrypt(message->keyId, &in, &frame[SECPDU_COUNTER_LENGTH],
                                     &frame[SECPDU_COUNTER_LENGTH + message->payloadLength]);
            if (result == E_OK)
            {
                result = CanIf_Transmit(message->canId, frame,
                                        (uint8_t)(SECPDU_OVERHEAD + message->payloadLength));
            }
            if (result != E_OK)
            {
                Dem_Report("TX_FAILED", message->name);
            }
        }
    }
    return result;
}

static void VerifyAndDeliver(uint8_t messageIndex, const uint8_t *data)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
    const uint64_t counter = GetCounter(data);

    if (counter <= Counter[messageIndex])
    {
        Dem_Report("FRESHNESS_FAILED", message->name);
    }
    else
    {
        uint8_t payload[BSW_MAX_PAYLOAD] = {0};
        uint8_t nonce[CSM_NONCE_LENGTH];
        uint8_t aad[AAD_LENGTH];
        const Csm_AeadInput in = {.nonce = nonce,
                                  .aad = aad,
                                  .aadLength = AAD_LENGTH,
                                  .input = &data[SECPDU_COUNTER_LENGTH],
                                  .inputLength = message->payloadLength};

        BuildNonceAndAad(message, counter, nonce, aad);
        if (Csm_AeadDecrypt(message->keyId, &in, &data[SECPDU_COUNTER_LENGTH + message->payloadLength],
                            payload) != E_OK)
        {
            Dem_Report("AUTH_FAILED", message->name);
        }
        else if (NvM_WriteCounter(message->dataId, counter) != E_OK)
        {
            /* 覚えられないまま受け入れると、再起動のあとに同じフレームを受け入れてしまう */
            Dem_Report("NVM_WRITE_FAILED", message->name);
        }
        else
        {
            /* カウンターを進めるのは、認証に通ったあとだけ（偽の大きな値で正規の要求を締め出させない） */
            Counter[messageIndex] = counter;
            if (Rte_OnMessage(messageIndex, payload) != E_OK)
            {
                Dem_Report("PAYLOAD_INVALID", message->name);
            }
        }
        (void)memset(payload, 0, sizeof(payload));
    }
}

void SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length)
{
    if (Initialized)
    {
        for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
        {
            if ((!Bsw_Messages[i].isTx) && (Bsw_Messages[i].canId == canId))
            {
                if (length != (SECPDU_OVERHEAD + Bsw_Messages[i].payloadLength))
                {
                    Dem_Report("LENGTH_INVALID", Bsw_Messages[i].name);
                }
                else
                {
                    VerifyAndDeliver(i, data);
                }
            }
        }
    }
}

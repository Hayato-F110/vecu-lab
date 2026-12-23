/* 守られた CAN フレームの組み立てと確かめ（SWR-010〜SWR-015）。
 * フレーム：[カウンター 8（ビッグエンディアン）][暗号文 n][認証タグ 16]
 * nonce   ：[data_id 2][0 0][カウンター 8]。メッセージごと・送るごとに必ず違う値になる
 * AAD     ：[can_id 4][data_id 2]。別の CAN ID に付け替えたフレームを断るため
 *           問いを使う要求（BSW_ROLE_COMMAND）は、後ろに [問い 8] を足す。フレームでは送らない
 */
#include <string.h>

#include "SecPdu_Parse.h"

#define AAD_BASE_LENGTH (6U)
#define AAD_MAX_LENGTH (AAD_BASE_LENGTH + CHALLENGE_LENGTH)
/* 送り手は、カウンターをまとめて予約して保存する。急に止まっても、使った値へ戻らない */
#define COUNTER_RESERVE (1024U)

static uint64_t Counter[BSW_MAX_MESSAGES];    /* 送り手：最後に使った値、受け手：最後に受け入れた値 */
static uint64_t ReservedTo[BSW_MAX_MESSAGES]; /* 送り手だけ：保存ずみの予約の上限 */
static SecPdu_ParseEntry ParseTable[BSW_MAX_MESSAGES]; /* 設定の表から、外側の解析に要る欄だけを写す */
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

/* 使い終わった中身を消す（新しい鍵が入ることがある）。volatile がないと、最適化で消されうる（CERT C MSC06-C）
 */
static void Wipe(uint8_t *data, uint32_t length)
{
    volatile uint8_t *const bytes = data;

    for (uint32_t i = 0U; i < length; i++)
    {
        bytes[i] = 0U;
    }
}

/* AAD の長さを返す。challenge がなければ NULL */
static uint32_t BuildNonceAndAad(const Bsw_MessageConfig *message, uint64_t counter, const uint8_t *challenge,
                                 uint8_t *nonce, uint8_t *aad)
{
    uint32_t aadLength = AAD_BASE_LENGTH;

    PutBigEndian(&nonce[0], message->dataId, 2U);
    nonce[2] = 0U;
    nonce[3] = 0U;
    PutBigEndian(&nonce[4], counter, SECPDU_COUNTER_LENGTH);
    PutBigEndian(&aad[0], message->canId, 4U);
    PutBigEndian(&aad[4], message->dataId, 2U);
    if (challenge != NULL)
    {
        (void)memcpy(&aad[AAD_BASE_LENGTH], challenge, CHALLENGE_LENGTH);
        aadLength = AAD_MAX_LENGTH;
    }
    return aadLength;
}

Std_ReturnType SecPdu_Init(void)
{
    Std_ReturnType result = E_OK;

    Initialized = false;
    Challenge_Init();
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
            ParseTable[i].canId = Bsw_Messages[i].canId;
            ParseTable[i].payloadLength = Bsw_Messages[i].payloadLength;
            ParseTable[i].isTx = Bsw_Messages[i].isTx;
        }
    }
    Initialized = (result == E_OK);
    return result;
}

Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result = E_NOT_OK;

    if (messageIndex < Bsw_MessageCount)
    {
        if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)
        {
            result = Challenge_Request(messageIndex, payload); /* 問いが届いてから送る */
        }
        else
        {
            result = SecPdu_Send(messageIndex, payload, NULL);
        }
    }
    return result;
}

Std_ReturnType SecPdu_Send(uint8_t messageIndex, const uint8_t *payload, const uint8_t *challenge)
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
            uint8_t aad[AAD_MAX_LENGTH];
            const uint64_t next = current + 1U;
            const uint32_t aadLength = BuildNonceAndAad(message, next, challenge, nonce, aad);
            const Csm_AeadInput in = {.nonce = nonce,
                                      .aad = aad,
                                      .aadLength = aadLength,
                                      .input = payload,
                                      .inputLength = message->payloadLength};

            Counter[messageIndex] = next; /* 送信に失敗しても、同じ値は二度と使わない */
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

/* 要求（COMMAND）だけは、有効な問いがなければ false。ほかのメッセージは問いを使わない */
static bool ReadChallenge(uint8_t messageIndex, uint8_t *challenge)
{
    bool ready = true;

    if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)
    {
        ready = Challenge_GetValid(messageIndex, challenge);
    }
    return ready;
}

/* 認証に通った中身を、役割ごとの行き先に渡す。SWC に届くのは、問いのやり取りと鍵の更新でないものだけ */
static Std_ReturnType Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
    Std_ReturnType result = E_OK;

    if (message->role == BSW_ROLE_START)
    {
        result = Challenge_OnStart(message->commandIndex, payload);
    }
    else if (message->role == BSW_ROLE_CHALLENGE)
    {
        Challenge_OnChallenge(message->commandIndex, payload);
    }
    else if (message->role == BSW_ROLE_KEY_UPDATE)
    {
        result = KeyM_OnUpdate(messageIndex, counter, payload);
    }
    else
    {
        result = Rte_OnMessage(messageIndex, payload);
    }
    return result;
}

static void StoreAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];

    if (message->role == BSW_ROLE_COMMAND)
    {
        /* 認証に通った要求1回で使い終わる。このあと断っても、同じ問いで試し直させない */
        Challenge_Use(messageIndex);
    }
    if (NvM_WriteCounter(message->dataId, counter) != E_OK)
    {
        /* 覚えられないまま受け入れると、再起動のあとに同じフレームを受け入れてしまう */
        Dem_Report("NVM_WRITE_FAILED", message->name);
    }
    else
    {
        /* カウンターを進めるのは、認証に通ったあとだけ（偽の大きな値で正規の要求を締め出させない） */
        Counter[messageIndex] = counter;
        if (Deliver(messageIndex, counter, payload) != E_OK)
        {
            Dem_Report("PAYLOAD_INVALID", message->name);
        }
    }
}

static void VerifyAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *data)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
    uint8_t challenge[CHALLENGE_LENGTH] = {0};

    if (counter <= Counter[messageIndex])
    {
        Dem_Report("FRESHNESS_FAILED", message->name);
    }
    else if (!ReadChallenge(messageIndex, challenge))
    {
        /* 止めておいた要求は、ここか、次の認証（別の問い）で断る。カウンターは変えない */
        Dem_Report("CHALLENGE_MISSING", message->name);
    }
    else
    {
        uint8_t payload[BSW_MAX_PAYLOAD] = {0};
        uint8_t nonce[CSM_NONCE_LENGTH];
        uint8_t aad[AAD_MAX_LENGTH];
        const uint32_t aadLength = BuildNonceAndAad(
            message, counter, (message->role == BSW_ROLE_COMMAND) ? challenge : NULL, nonce, aad);
        const Csm_AeadInput in = {.nonce = nonce,
                                  .aad = aad,
                                  .aadLength = aadLength,
                                  .input = &data[SECPDU_COUNTER_LENGTH],
                                  .inputLength = message->payloadLength};

        if (Csm_AeadDecrypt(message->keyId, &in, &data[SECPDU_COUNTER_LENGTH + message->payloadLength],
                            payload) != E_OK)
        {
            Dem_Report("AUTH_FAILED", message->name);
        }
        else
        {
            StoreAndDeliver(messageIndex, counter, payload);
        }
        Wipe(payload, sizeof(payload));
    }
}

void SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length)
{
    if (Initialized)
    {
        SecPdu_ParseResult parsed;

        SecPdu_Parse(ParseTable, Bsw_MessageCount, canId, data, length, &parsed);
        if (parsed.status == (uint8_t)SECPDU_PARSE_BAD_LENGTH)
        {
            Dem_Report("LENGTH_INVALID", Bsw_Messages[parsed.messageIndex].name);
        }
        else if (parsed.status == (uint8_t)SECPDU_PARSE_OK)
        {
            VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);
        }
        else
        {
            /* 受け取るメッセージではない。ほかの ECU 宛てなので、記録もしない */
        }
    }
}

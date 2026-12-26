/* 守られたフレームを送る側：カウンターの予約、暗号化、CAN への送信（SWR-010・SWR-014） */
#include "SecPdu_Tx.h"

#include "SecPdu_Bind.h"

/* カウンターをまとめて予約して保存する。急に止まっても、使った値へ戻らない */
#define COUNTER_RESERVE (1024U)
#define RESERVE_AGAIN_AT (COUNTER_RESERVE / 2U) /* 残りがこれだけになったら、次を予約する */

static uint64_t LastUsed[BSW_MAX_MESSAGES];   /* 最後に使った値 */
static uint64_t ReservedTo[BSW_MAX_MESSAGES]; /* 保存ずみの予約の上限 */
static bool Reserving[BSW_MAX_MESSAGES];      /* 次の予約を保存している */
static uint64_t ReservingTo[BSW_MAX_MESSAGES];

static void CollectReservation(uint8_t messageIndex);
static void KeepReserved(uint8_t messageIndex);
static bool IsCounterReady(uint8_t messageIndex);
static Std_ReturnType SendFrame(const Bsw_MessageConfig *message, const uint8_t *payload,
                                const SecPdu_Freshness *fresh);

Std_ReturnType SecPduTx_Init(uint8_t messageIndex, uint64_t stored)
{
    Std_ReturnType result = E_OK;

    LastUsed[messageIndex] = stored;
    ReservedTo[messageIndex] = stored;
    Reserving[messageIndex] = false;
    if (stored <= (UINT64_MAX - COUNTER_RESERVE))
    {
        ReservedTo[messageIndex] = stored + COUNTER_RESERVE;
        result = NvM_WriteCounter(Bsw_Messages[messageIndex].dataId, ReservedTo[messageIndex]);
    }
    else
    {
        /* 使い切っている。起動はして、送るときに断る */
    }
    return result;
}

/* 頼んだ予約の保存が終わっていれば、使える範囲を広げる */
static void CollectReservation(uint8_t messageIndex)
{
    if (Reserving[messageIndex])
    {
        const NvM_Status status = NvM_GetStatus(Bsw_Messages[messageIndex].dataId);

        Reserving[messageIndex] = (status == NVM_BUSY);
        if (status == NVM_DONE)
        {
            ReservedTo[messageIndex] = ReservingTo[messageIndex];
        }
        else
        {
            /* 保存の途中か、失敗。使える範囲は、前のまま */
        }
    }
    else
    {
        /* 頼んだ予約はない */
    }
}

/* 残りが半分になったら、次の予約を頼む。使い切る前に終わるので、送信は保存を待たない */
static void KeepReserved(uint8_t messageIndex)
{
    const uint64_t current = LastUsed[messageIndex];

    CollectReservation(messageIndex);
    if ((!Reserving[messageIndex]) && ((ReservedTo[messageIndex] - current) <= RESERVE_AGAIN_AT))
    {
        Reserving[messageIndex] = true;
        ReservingTo[messageIndex] = current + COUNTER_RESERVE;
        /* 前の予約の値に戻ると nonce を使い回すので、両方の欄に書く */
        NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, ReservingTo[messageIndex], true);
        CollectReservation(messageIndex);
    }
    else
    {
        /* 保存を待っているか、まだ半分より多く残っている */
    }
}

/* 次のカウンターを使ってよいか。だめなら、理由を記録する */
static bool IsCounterReady(uint8_t messageIndex)
{
    const char *const name = Bsw_Messages[messageIndex].name;
    const uint64_t current = LastUsed[messageIndex];
    bool ready = false;

    if (current > (UINT64_MAX - COUNTER_RESERVE))
    {
        Dem_Report("COUNTER_EXHAUSTED", name);
    }
    else
    {
        KeepReserved(messageIndex);
        /* 保存が先、送信があと。逆だと、保存の前に止まったとき同じ nonce を使う */
        ready = (current < ReservedTo[messageIndex]);
        if (!ready)
        {
            Dem_Report("NVM_WRITE_FAILED", name);
        }
        else
        {
            /* 予約した範囲の中。送ってよい */
        }
    }
    return ready;
}

/* fresh の値で守ったフレームを作り、CAN に出す */
static Std_ReturnType SendFrame(const Bsw_MessageConfig *message, const uint8_t *payload,
                                const SecPdu_Freshness *fresh)
{
    uint8_t frame[SECPDU_MAX_FRAME] = {0};
    const Csm_AeadOutput out = {.data = &frame[SECPDU_COUNTER_LENGTH],
                                .tag = &frame[SECPDU_COUNTER_LENGTH + message->payloadLength]};
    Csm_AeadInput in = {.input = payload, .inputLength = message->payloadLength};
    SecPdu_Binding binding;
    Std_ReturnType result;

    SecPdu_Bind(message, fresh, &binding);
    in.nonce = binding.nonce;
    in.aad = binding.aad;
    in.aadLength = binding.aadLength;
    SecPdu_PutBigEndian(frame, fresh->counter, SECPDU_COUNTER_LENGTH);
    result = Csm_AeadEncrypt(message->keyId, &in, &out);
    if (result == E_OK)
    {
        result = CanIf_Transmit(message->canId, frame, (uint8_t)(SECPDU_OVERHEAD + message->payloadLength));
    }
    else
    {
        /* 暗号化できない。平文のまま送らない */
    }
    return result;
}

Std_ReturnType SecPduTx_Send(uint8_t messageIndex, const uint8_t *payload, const uint8_t *challenge)
{
    Std_ReturnType result = E_NOT_OK;

    if (IsCounterReady(messageIndex))
    {
        const SecPdu_Freshness fresh = {.counter = LastUsed[messageIndex] + 1U, .challenge = challenge};

        LastUsed[messageIndex] = fresh.counter; /* 送信に失敗しても、同じ値は二度と使わない */
        result = SendFrame(&Bsw_Messages[messageIndex], payload, &fresh);
        if (result != E_OK)
        {
            Dem_Report("TX_FAILED", Bsw_Messages[messageIndex].name);
        }
        else
        {
            /* 送った */
        }
    }
    else
    {
        /* 理由は記録した。送らない */
    }
    return result;
}

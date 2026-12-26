/* 守られたフレームを送る側：カウンターの予約、暗号化、CAN への送信（SWR-010・SWR-014） */
#include "SecPdu_Tx.h"

#include <string.h>

/* カウンターをまとめて予約して保存する。急に止まっても、使った値へ戻らない */
#define RESERVE_AGAIN_AT (512U) /* 残りがこれだけになったら、次を予約する */
#define COUNTER_RESERVE (2U * RESERVE_AGAIN_AT)

static uint64_t LastUsed[BSW_MAX_MESSAGES];   /* 最後に使った値 */
static uint64_t ReservedTo[BSW_MAX_MESSAGES]; /* 保存ずみの予約の上限 */
static bool Reserving[BSW_MAX_MESSAGES];      /* 次の予約を保存している */
static uint64_t ReservingTo[BSW_MAX_MESSAGES];

static void CollectReservation(uint8_t messageIndex);
static void KeepReserved(uint8_t messageIndex);
static bool IsCounterReady(uint8_t messageIndex);
static Std_ReturnType SendFrame(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload);

Std_ReturnType SecPduTx_Init(uint8_t messageIndex, uint64_t stored)
{
    Std_ReturnType result;

    result = E_OK;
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
        NvM_Status status;

        status = NvM_GetStatus(Bsw_Messages[messageIndex].dataId);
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
    uint64_t current;

    current = LastUsed[messageIndex];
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
    const char *name;
    uint64_t current;
    bool ready;

    name = Bsw_Messages[messageIndex].name;
    current = LastUsed[messageIndex];
    ready = false;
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
static Std_ReturnType SendFrame(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload)
{
    static uint8_t frame[SECPDU_MAX_FRAME];
    static SecPdu_Binding binding;
    const Bsw_MessageConfig *message;
    Csm_AeadInput in;
    Csm_AeadOutput out;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    (void)memset(frame, 0, sizeof(frame));
    SecPdu_Bind(messageIndex, fresh, &binding);
    in.nonce = binding.nonce;
    in.aad = binding.aad;
    in.aadLength = binding.aadLength;
    in.input = payload;
    in.inputLength = message->payloadLength;
    in.tag = NULL; /* 復号だけが使う */
    out.data = &frame[SECPDU_COUNTER_LENGTH];
    out.tag = &frame[SECPDU_COUNTER_LENGTH + message->payloadLength];
    SecPdu_PutBigEndian(frame, fresh.counter, SECPDU_COUNTER_LENGTH);
    result = (payload == NULL) ? E_NOT_OK : Csm_AeadEncrypt(message->keyId, in, out);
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

Std_ReturnType SecPduTx_Send(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if ((payload != NULL) && IsCounterReady(messageIndex))
    {
        SecPdu_Freshness next;

        next.counter = LastUsed[messageIndex] + 1U;
        next.challenge = fresh.challenge;
        LastUsed[messageIndex] = next.counter; /* 送信に失敗しても、同じ値は二度と使わない */
        result = SendFrame(messageIndex, next, payload);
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
        /* 中身がないか、カウンターを使えない（理由は記録した）。送らない */
    }
    return result;
}

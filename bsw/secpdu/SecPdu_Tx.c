/* 守られたフレームを送る側：カウンターの予約、暗号化、CAN への送信（SWR-010・SWR-014） */
#include "SecPdu_Tx.h"

#include <stddef.h>

#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "NvM.h"
#include "SecPdu.h"

/* カウンターをまとめて予約して保存する。急に止まっても、使った値へ戻らない */
#define RESERVE_AGAIN_AT (512U) /* 残りがこれだけになったら、次を予約する */
#define COUNTER_RESERVE (1024U)
#define COUNTER_LIMIT (18446744073709550591U) /* これを超えたら、次を予約できない */

_Static_assert(COUNTER_RESERVE == (2U * RESERVE_AGAIN_AT), "予約の量");
_Static_assert(COUNTER_LIMIT == (UINT64_MAX - COUNTER_RESERVE), "予約できる上限");

static void CollectReservation(uint8_t messageIndex);
static void KeepReserved(uint8_t messageIndex);
static uint8_t IsCounterReady(uint8_t messageIndex);
static Std_ReturnType Protect(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload);
static Std_ReturnType SendFrame(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload);

static const SecPdu_Binding NoBinding = {.aadLength = 0U};

static uint64_t LastUsed[BSW_MAX_MESSAGES];   /* 最後に使った値 */
static uint64_t ReservedTo[BSW_MAX_MESSAGES]; /* 保存ずみの予約の上限 */
static uint8_t Reserving[BSW_MAX_MESSAGES];   /* 次の予約を保存している */
static uint64_t ReservingTo[BSW_MAX_MESSAGES];
static uint8_t Frame[SECPDU_MAX_FRAME]; /* 送るフレーム */

Std_ReturnType SecPduTx_Init(uint8_t messageIndex, uint64_t stored)
{
    Std_ReturnType result;

    result = E_OK;
    LastUsed[messageIndex] = stored;
    ReservedTo[messageIndex] = stored;
    Reserving[messageIndex] = FALSE;
    if (stored <= COUNTER_LIMIT)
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
    NvM_Status status;

    status = NVM_BUSY;
    if (Reserving[messageIndex] == TRUE)
    {
        status = NvM_GetStatus(Bsw_Messages[messageIndex].dataId);
        if (status == NVM_BUSY)
        {
            Reserving[messageIndex] = TRUE;
        }
        else
        {
            Reserving[messageIndex] = FALSE;
        }
    }
    else
    {
        /* 頼んだ予約はない */
    }
    if (status == NVM_DONE)
    {
        ReservedTo[messageIndex] = ReservingTo[messageIndex];
    }
    else
    {
        /* 頼んでいないか、保存の途中か、失敗。使える範囲は、前のまま */
    }
}

/* 残りが半分になったら、次の予約を頼む。使い切る前に終わるので、送信は保存を待たない */
static void KeepReserved(uint8_t messageIndex)
{
    uint64_t current;
    uint64_t again;

    current = LastUsed[messageIndex];
    CollectReservation(messageIndex);
    again = current + RESERVE_AGAIN_AT;
    if ((Reserving[messageIndex] == FALSE) && (ReservedTo[messageIndex] <= again))
    {
        Reserving[messageIndex] = TRUE;
        ReservingTo[messageIndex] = current + COUNTER_RESERVE;
        /* 前の予約の値に戻ると nonce を使い回すので、両方の欄に書く */
        NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, ReservingTo[messageIndex], TRUE);
        CollectReservation(messageIndex);
    }
    else
    {
        /* 保存を待っているか、まだ半分より多く残っている */
    }
}

/* 次のカウンターを使ってよいか。だめなら、理由を記録する */
static uint8_t IsCounterReady(uint8_t messageIndex)
{
    const char *name;
    uint64_t current;
    uint8_t ready;

    name = Bsw_Messages[messageIndex].name;
    current = LastUsed[messageIndex];
    ready = FALSE;
    if (current > COUNTER_LIMIT)
    {
        Dem_Report(DEM_COUNTER_EXHAUSTED, name);
    }
    else
    {
        KeepReserved(messageIndex);
        /* 保存が先、送信があと。逆だと、保存の前に止まったとき同じ nonce を使う */
        if (current < ReservedTo[messageIndex])
        {
            ready = TRUE;
            /* 予約した範囲の中。送ってよい */
        }
        else
        {
            ready = FALSE;
            Dem_Report(DEM_NVM_WRITE_FAILED, name);
        }
    }
    return ready;
}

/* fresh の値で守ったフレームを作り、CAN に出す */
static Std_ReturnType SendFrame(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload)
{
    const Bsw_MessageConfig *message;
    Std_ReturnType result;
    uint8_t length;

    message = &Bsw_Messages[messageIndex];
    length = (uint8_t)(SECPDU_OVERHEAD + message->payloadLength);
    result = E_NOT_OK;
    if (payload != NULL)
    {
        result = Protect(messageIndex, fresh, payload);
    }
    else
    {
        /* 送る中身がない */
    }
    if (result == E_OK)
    {
        result = CanIf_Transmit(message->canId, Frame, length);
    }
    else
    {
        /* 暗号化できない。平文のまま送らない */
    }
    return result;
}

/* fresh の値で守ったフレームを、Frame に作る */
static Std_ReturnType Protect(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload)
{
    static SecPdu_Binding binding;
    const Bsw_MessageConfig *message;
    Csm_AeadInput in;
    Csm_AeadOutput out;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    result = E_NOT_OK;
    SecPdu_Wipe(Frame, SECPDU_MAX_FRAME);
    SecPdu_Bind(messageIndex, fresh, &binding);
    in.nonce = binding.nonce;
    in.aad = binding.aad;
    in.aadLength = binding.aadLength;
    in.input = payload;
    in.inputLength = message->payloadLength;
    in.tag = NULL; /* 復号だけが使う */
    out.data = &Frame[SECPDU_COUNTER_LENGTH];
    out.tag = &Frame[SECPDU_COUNTER_LENGTH + message->payloadLength];
    SecPdu_PutBigEndian(Frame, fresh.counter, SECPDU_COUNTER_LENGTH);
    if (payload != NULL)
    {
        result = Csm_AeadEncrypt(message->keyId, in, out);
    }
    else
    {
        /* 起きない。SendFrame が確かめた */
    }
    binding = NoBinding;
    return result;
}

Std_ReturnType SecPduTx_Send(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload)
{
    Std_ReturnType result;
    uint8_t ready;
    SecPdu_Freshness next;

    result = E_NOT_OK;
    ready = FALSE;
    if (payload != NULL)
    {
        ready = IsCounterReady(messageIndex);
    }
    else
    {
        /* 中身がない。カウンターも使わない */
    }
    if (ready == TRUE)
    {
        next.counter = LastUsed[messageIndex] + 1U;
        next.challenge = fresh.challenge;
        LastUsed[messageIndex] = next.counter; /* 送信に失敗しても、同じ値は二度と使わない */
        result = SendFrame(messageIndex, next, payload);
        if (result != E_OK)
        {
            Dem_Report(DEM_TX_FAILED, Bsw_Messages[messageIndex].name);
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

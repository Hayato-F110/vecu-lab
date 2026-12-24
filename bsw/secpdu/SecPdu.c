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
/* 保存がこれより長くかかったフレームは渡さない。古い車速を、新しい値と信じないため（SWR-024）。
 * 鍵の更新は2周期待つことがあるので、設定で許す周期（tick_ms）の上限は、この3分の1。
 * 変えるときは、生成器の MAX_TICK_MS も直す */
#define HOLD_LIMIT_MS (200U)

/* 認証に通り、カウンターの保存を待っているフレーム。メッセージごとに1つまで */
typedef struct
{
    uint64_t counter;
    uint64_t highest; /* 認証に通った、いちばん大きい番号。待つ間に捨てたフレームも含む */
    uint32_t tick;    /* 届いた時刻 */
    uint8_t payload[BSW_MAX_PAYLOAD];
    bool active;
    bool dropped;     /* 捨てたフレーム。番号を覚えるだけで、中身は渡さない */
    bool keyReplaced; /* 待っている間に、守っていた鍵が替わった */
    bool busyReported;
} HeldFrame;

static uint64_t Counter[BSW_MAX_MESSAGES];    /* 送り手：最後に使った値、受け手：最後に受け入れた値 */
static uint64_t ReservedTo[BSW_MAX_MESSAGES]; /* 送り手だけ：保存ずみの予約の上限 */
static bool Reserving[BSW_MAX_MESSAGES];      /* 送り手だけ：次の予約を保存している */
static uint64_t ReservingTo[BSW_MAX_MESSAGES];
static HeldFrame Held[BSW_MAX_MESSAGES];
static uint8_t Order[BSW_MAX_MESSAGES]; /* Held の番号を、届いた順に並べる */
static uint8_t HeldCount = 0U;
static bool DataDelivered = false; /* 起動してから、届いた周期より後で、SWC に渡したことがある */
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

/* 起動のとき、保存した値を読む。送り手の予約と、ない時のファイルは、ここで保存しておく。
 * 動き始めてからだと、最初の解錠で、問いの期限の中の保存が増える */
static Std_ReturnType LoadCounter(uint8_t messageIndex)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
    uint64_t stored = 0U;
    const Std_ReturnType read = NvM_ReadCounter(message->dataId, &stored);
    Std_ReturnType result = E_OK;

    Counter[messageIndex] = stored;
    ReservedTo[messageIndex] = stored;
    Reserving[messageIndex] = false;
    if (read == E_NOT_OK)
    {
        /* 壊れた値で動くと、再送を受け入れたり nonce を使い回したりする。動かさない */
        Dem_Report("NVM_COUNTER_INVALID", message->name);
        result = E_NOT_OK;
    }
    else if (message->isTx && (stored <= (UINT64_MAX - COUNTER_RESERVE)))
    {
        ReservedTo[messageIndex] = stored + COUNTER_RESERVE;
        result = NvM_WriteCounter(message->dataId, ReservedTo[messageIndex]);
    }
    else if (read == E_NO_DATA)
    {
        result = NvM_WriteCounter(message->dataId, stored);
    }
    else
    {
        /* 受け手の値を読めた。または、送り手が使い切っている（送るときに断る） */
    }
    if ((result != E_OK) && (read != E_NOT_OK))
    {
        Dem_Report("NVM_WRITE_FAILED", message->name);
    }
    return result;
}

Std_ReturnType SecPdu_Init(void)
{
    Std_ReturnType result = E_OK;

    Initialized = false;
    HeldCount = 0U;
    DataDelivered = false;
    Wipe((uint8_t *)Held, sizeof(Held));
    Challenge_Init();
    if (Bsw_MessageCount > BSW_MAX_MESSAGES)
    {
        result = E_NOT_OK;
    }
    for (uint8_t i = 0U; (i < Bsw_MessageCount) && (result == E_OK); i++)
    {
        result = LoadCounter(i);
        ParseTable[i].canId = Bsw_Messages[i].canId;
        ParseTable[i].payloadLength = Bsw_Messages[i].payloadLength;
        ParseTable[i].isTx = Bsw_Messages[i].isTx;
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
    }
}

/* 残りが半分になったら、次の予約を頼む。使い切る前に終わるので、送信は保存を待たない */
static void KeepReserved(uint8_t messageIndex)
{
    const uint64_t current = Counter[messageIndex];

    CollectReservation(messageIndex);
    if ((!Reserving[messageIndex]) && ((ReservedTo[messageIndex] - current) <= (COUNTER_RESERVE / 2U)))
    {
        Reserving[messageIndex] = true;
        ReservingTo[messageIndex] = current + COUNTER_RESERVE;
        /* 前の予約の値に戻ると nonce を使い回すので、両方の欄に書く */
        NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, ReservingTo[messageIndex], true);
        CollectReservation(messageIndex);
    }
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
        else
        {
            KeepReserved(messageIndex);
            if (current >= ReservedTo[messageIndex])
            {
                /* 保存が先、送信があと。逆だと、保存の前に止まったとき同じ nonce を使う */
                Dem_Report("NVM_WRITE_FAILED", message->name);
                result = E_NOT_OK;
            }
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

/* SWC へ渡すメッセージか（問いの手順と鍵の更新は、BSW の中で終わる） */
static bool IsForSwc(uint8_t messageIndex)
{
    const Bsw_MessageRole role = Bsw_Messages[messageIndex].role;

    return (role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND);
}

/* 渡さずに捨てる。問いを待っている操作には、届かなかったことを伝える */
static void Discard(uint8_t messageIndex, const char *reason)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];

    Dem_Report(reason, message->name);
    if (message->role == BSW_ROLE_CHALLENGE)
    {
        Challenge_OnLost(message->commandIndex);
    }
}

/* 番号の保存を頼み、届いた順の列に並べる。中身は、呼ぶ側が入れる */
static void Enqueue(uint8_t messageIndex, uint64_t counter, bool dropped)
{
    HeldFrame *const held = &Held[messageIndex];

    held->counter = counter;
    held->highest = counter;
    held->tick = Os_GetTick();
    held->active = true;
    held->dropped = dropped;
    held->keyReplaced = false;
    held->busyReported = false;
    Order[HeldCount] = messageIndex;
    HeldCount++;
    /* 鍵の更新は問いで守られていない。前の値に戻ると再送が通るので、両方の欄に書く */
    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, counter,
                       Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE);
}

/* 保存が終わったフレームを片付ける。渡すのは、保存できたときだけ */
static void Finish(uint8_t messageIndex, bool stored)
{
    HeldFrame *const held = &Held[messageIndex];
    const bool newerDropped = (held->highest > held->counter); /* 待つ間に、次のフレームを捨てた */
    bool newerIsLost = newerDropped;

    held->active = false;
    if (!stored)
    {
        /* 覚えられないまま受け入れると、再起動のあとに同じフレームを受け入れてしまう */
        Discard(messageIndex, "NVM_WRITE_FAILED");
        if (held->dropped)
        {
            Counter[messageIndex] = held->counter; /* 捨てたフレームは、少なくとも動いている間は断る */
        }
    }
    else
    {
        /* カウンターを進めるのは、認証に通ったあとだけ（偽の大きな値で正規の要求を締め出させない） */
        Counter[messageIndex] = held->counter;
        if (held->dropped)
        {
            /* 捨てたことは、届いたときに記録した */
        }
        else if (held->keyReplaced)
        {
            Discard(messageIndex, "KEY_REPLACED");
        }
        else if ((Os_GetTick() - held->tick) >= (HOLD_LIMIT_MS / Bsw_TickMs))
        {
            Discard(messageIndex, "NVM_LATE");
            newerIsLost = true;
        }
        else if (Deliver(messageIndex, held->counter, held->payload) != E_OK)
        {
            Dem_Report("PAYLOAD_INVALID", Bsw_Messages[messageIndex].name);
        }
        else
        {
            /* 渡した */
        }
    }
    Wipe(held->payload, sizeof(held->payload));
    if (newerIsLost && IsForSwc(messageIndex))
    {
        /* 新しい車速があったと分かっているので、前の「停車中」で解錠・鍵の更新をさせない */
        Rte_OnMessageLost(messageIndex);
    }
    if (newerDropped)
    {
        /* 待つ間に捨てたフレームの番号も覚える。録っておいて、あとで流しても通らない */
        Enqueue(messageIndex, held->highest, true);
    }
}

/* 保存が終わった分を、届いた順に渡す。後から届いた解錠の要求が、先に届いた車速や鍵の更新を追い越さない。
 * 前の周期までに届いた車速などを渡した周期では、鍵の更新は次の周期まで待つ。SWC が新しい車速で、
 * 車の状態を知らせ直すため（同じ周期に届いた車速は、まだ使わない。SWR-036）。
 * 1周期に何度も呼ばれる（フレームが届くたび）ので、渡したことは周期の番号で覚える */
void SecPdu_MainFunction(void)
{
    static uint32_t deliveredTick = 0U; /* 最後に渡した周期 */
    bool ready = true;

    while ((HeldCount > 0U) && ready)
    {
        const uint8_t first = Order[0];
        const Bsw_MessageRole role = Bsw_Messages[first].role;
        const NvM_Status status = NvM_GetStatus(Bsw_Messages[first].dataId);
        const bool sameTick = DataDelivered && (deliveredTick == Os_GetTick());

        ready = (status != NVM_BUSY) && ((!sameTick) || (role != BSW_ROLE_KEY_UPDATE));
        if (ready)
        {
            const bool waited = (Held[first].tick != Os_GetTick());

            HeldCount--;
            for (uint8_t i = 0U; i < HeldCount; i++)
            {
                Order[i] = Order[i + 1U];
            }
            Finish(first, status == NVM_DONE);
            if (waited && IsForSwc(first))
            {
                DataDelivered = true;
                deliveredTick = Os_GetTick();
            }
        }
    }
}

void SecPdu_DropHeld(uint8_t keyId)
{
    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
    {
        if (Held[i].active && (Bsw_Messages[i].keyId == keyId))
        {
            Held[i].keyReplaced = true;
        }
    }
}

/* 届いた時点で決めることを決めてから、カウンターの保存を頼む */
static void Hold(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
    HeldFrame *const held = &Held[messageIndex];

    if (message->role == BSW_ROLE_COMMAND)
    {
        /* 認証に通った要求1回で使い終わる。このあと断っても、同じ問いで試し直させない */
        Challenge_Use(messageIndex);
    }
    if (held->active)
    {
        /* 前のフレームの保存が終わっていない。ためると、古い値があとから届くので捨てる */
        if (!held->busyReported)
        {
            Dem_Report("NVM_BUSY", message->name);
        }
        held->busyReported = true;
        held->highest = counter;
    }
    else
    {
        if (message->role == BSW_ROLE_CHALLENGE)
        {
            Challenge_OnArrival(message->commandIndex);
        }
        else if (message->role == BSW_ROLE_KEY_UPDATE)
        {
            KeyM_OnArrival(messageIndex);
        }
        else
        {
            /* 届いた時点で決めることはない */
        }
        (void)memcpy(held->payload, payload, sizeof(held->payload));
        Enqueue(messageIndex, counter, false);
        SecPdu_MainFunction();
    }
}

static void VerifyAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *data)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];
    const HeldFrame *const held = &Held[messageIndex];
    const uint64_t last = held->active ? held->highest : Counter[messageIndex]; /* 保存中の値とも比べる */
    uint8_t challenge[CHALLENGE_LENGTH] = {0};

    if (counter <= last)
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
            Hold(messageIndex, counter, payload);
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
        if (parsed.status == SECPDU_PARSE_BAD_LENGTH)
        {
            Dem_Report("LENGTH_INVALID", Bsw_Messages[parsed.messageIndex].name);
        }
        else if (parsed.status == SECPDU_PARSE_OK)
        {
            VerifyAndDeliver(parsed.messageIndex, parsed.counter, data);
        }
        else
        {
            /* 受け取るメッセージではない。ほかの ECU 宛てなので、記録もしない */
        }
    }
}

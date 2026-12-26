/* 守られた CAN フレームの窓口と、受ける側（SWR-010〜SWR-015）。
 * 送る側は SecPdu_Tx.c、フレームの並びは SecPdu_Bind.h */
#include <string.h>

#include "SecPdu_Bind.h"
#include "SecPdu_Parse.h"
#include "SecPdu_Tx.h"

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

static uint64_t Counter[BSW_MAX_MESSAGES]; /* 受けるメッセージだけ：最後に受け入れた値 */
static HeldFrame Held[BSW_MAX_MESSAGES];
static uint8_t Order[BSW_MAX_MESSAGES]; /* Held の番号を、届いた順に並べる */
static uint8_t HeldCount = 0U;
static bool DataDelivered = false; /* 起動してから、届いた周期より後で、SWC に渡した（捨てた）ことがある */
static SecPdu_ParseEntry ParseTable[BSW_MAX_MESSAGES]; /* 設定の表から、外側の解析に要る欄だけを写す */
static bool Initialized = false;

static void Wipe(uint8_t *data, uint32_t length);
static Std_ReturnType LoadCounter(uint8_t messageIndex);
static bool ReadChallenge(uint8_t messageIndex, uint8_t *challenge);
static Std_ReturnType Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);
static bool IsForSwc(uint8_t messageIndex);
static void Discard(uint8_t messageIndex, const char *reason);
static void Enqueue(uint8_t messageIndex, uint64_t counter, bool dropped);
static bool Release(uint8_t messageIndex);
static void Reject(uint8_t messageIndex);
static void Finish(uint8_t messageIndex, bool stored);
static void NotifyArrival(uint8_t messageIndex);
static void Hold(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);
static void VerifyAndDeliver(uint8_t messageIndex, uint64_t counter, const uint8_t *data);

/* 使い終わった中身を消す（新しい鍵が入ることがある）。
 * volatile がないと、この処理ごと最適化で消されうる（CERT C MSC06-C） */
static void Wipe(uint8_t *data, uint32_t length)
{
    volatile uint8_t *const bytes = data;

    for (uint32_t i = 0U; i < length; i++)
    {
        bytes[i] = 0U;
    }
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
    if (read == E_NOT_OK)
    {
        /* 壊れた値で動くと、再送を受け入れたり nonce を使い回したりする。動かさない */
        Dem_Report("NVM_COUNTER_INVALID", message->name);
        result = E_NOT_OK;
    }
    else if (message->isTx)
    {
        result = SecPduTx_Init(messageIndex, stored);
    }
    else if (read == E_NO_DATA)
    {
        result = NvM_WriteCounter(message->dataId, stored);
    }
    else
    {
        /* 受け手の値を読めた */
    }
    if ((result != E_OK) && (read != E_NOT_OK))
    {
        Dem_Report("NVM_WRITE_FAILED", message->name);
    }
    else
    {
        /* できた。または、読めないことを、上で記録した */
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
    if (Bsw_Ecu.messageCount > BSW_MAX_MESSAGES)
    {
        result = E_NOT_OK;
    }
    else
    {
        /* 表に入る */
    }
    for (uint8_t i = 0U; (i < Bsw_Ecu.messageCount) && (result == E_OK); i++)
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

    if (messageIndex < Bsw_Ecu.messageCount)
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
    else
    {
        /* 表にない番号。送らない */
    }
    return result;
}

Std_ReturnType SecPdu_Send(uint8_t messageIndex, const uint8_t *payload, const uint8_t *challenge)
{
    Std_ReturnType result = E_NOT_OK;

    if (Initialized && (messageIndex < Bsw_Ecu.messageCount) && Bsw_Messages[messageIndex].isTx)
    {
        result = SecPduTx_Send(messageIndex, payload, challenge);
    }
    else
    {
        /* 準備ができていないか、自分が送るメッセージではない */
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
    else
    {
        /* 問いを使わない。challenge には書かない */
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
    else
    {
        /* 待っている操作はない */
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

/* カウンターを保存できたフレームを渡す。遅すぎて渡さなかったら false。
 * 時計が一周しても、待った時間は正しい（符号なしの引き算の折り返しを、わざと使う）。
 * 例外は、保存が一周の時間より長く止まったとき（docs/standard/06-safety-and-security.md の「残るリスク」） */
static bool Release(uint8_t messageIndex)
{
    const HeldFrame *const held = &Held[messageIndex];
    bool inTime = true;

    if (held->dropped)
    {
        /* 捨てたことは、届いたときに記録した */
    }
    else if (held->keyReplaced)
    {
        Discard(messageIndex, "KEY_REPLACED");
    }
    else if ((Os_GetTick() - held->tick) >= (HOLD_LIMIT_MS / Bsw_Ecu.tickMs))
    {
        Discard(messageIndex, "NVM_LATE");
        inTime = false;
    }
    else if (Deliver(messageIndex, held->counter, held->payload) != E_OK)
    {
        Dem_Report("PAYLOAD_INVALID", Bsw_Messages[messageIndex].name);
    }
    else
    {
        /* 渡した */
    }
    return inTime;
}

/* カウンターを保存できなかったフレームを断る。
 * 覚えられないまま受け入れると、再起動のあとに同じフレームを受け入れてしまう */
static void Reject(uint8_t messageIndex)
{
    const HeldFrame *const held = &Held[messageIndex];

    Discard(messageIndex, "NVM_WRITE_FAILED");
    if (held->dropped)
    {
        Counter[messageIndex] = held->counter; /* 捨てたフレームは、少なくとも動いている間は断る */
    }
    else
    {
        /* カウンターを進めない。送り直したフレームを、もう一度確かめられる */
    }
}

/* 保存が終わったフレームを片付ける。渡すのは、保存できたときだけ */
static void Finish(uint8_t messageIndex, bool stored)
{
    HeldFrame *const held = &Held[messageIndex];
    const bool newerDropped = (held->highest > held->counter); /* 待つ間に、次のフレームを捨てた */
    bool inTime = true;

    held->active = false;
    if (!stored)
    {
        Reject(messageIndex);
    }
    else
    {
        /* カウンターを進めるのは、認証に通ったあとだけ（偽の大きな値で正規の要求を締め出させない） */
        Counter[messageIndex] = held->counter;
        inTime = Release(messageIndex);
    }
    Wipe(held->payload, sizeof(held->payload));
    if ((newerDropped || (!inTime)) && IsForSwc(messageIndex))
    {
        /* 新しい車速があったと分かっているので、前の「停車中」で解錠・鍵の更新をさせない */
        Rte_OnMessageLost(messageIndex);
    }
    else
    {
        /* 新しい値を捨てていないか、SWC が使わないメッセージ */
    }
    if (newerDropped)
    {
        /* 待つ間に捨てたフレームの番号も覚える。録っておいて、あとで流しても通らない */
        Enqueue(messageIndex, held->highest, true);
    }
    else
    {
        /* 待つ間に捨てたフレームはない */
    }
}

/* 保存が終わった分を、届いた順に渡す。後から届いた解錠の要求が、先に届いた車速や鍵の更新を追い越さない。
 * 前の周期までに届いた車速などを渡した（捨てた）周期では、鍵の更新は次の周期まで待つ。SWC が新しい車速で、
 * 車の状態を知らせ直すため（同じ周期に届いた車速は、まだ使わない。SWR-036）。
 * 1周期に何度も呼ばれる（フレームが届くたび）ので、渡したことは周期の番号で覚える */
void SecPdu_MainFunction(void)
{
    /* 最後に渡した（捨てた）周期。時計が一周して同じ番号になっても、鍵の更新が1周期遅れるだけ */
    static uint32_t deliveredTick = 0U;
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
            else
            {
                /* この周期に届いた値か、SWC が使わないもの。鍵の更新を待たせない */
            }
        }
        else
        {
            /* 先頭がまだ渡せない。追い越さないよう、後ろも次の周期まで待つ */
        }
    }
}

void SecPdu_DropHeld(uint8_t keyId)
{
    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (Held[i].active && (Bsw_Messages[i].keyId == keyId))
        {
            Held[i].keyReplaced = true;
        }
        else
        {
            /* 待っていないか、別の鍵で守られたフレーム */
        }
    }
}

/* 届いた時点の車の状態や時刻で決めるものに、届いたことを伝える */
static void NotifyArrival(uint8_t messageIndex)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[messageIndex];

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
    else
    {
        /* 問いを使わない */
    }
    if (held->active)
    {
        /* 前のフレームの保存が終わっていない。ためると、古い値があとから届くので捨てる */
        if (!held->busyReported)
        {
            Dem_Report("NVM_BUSY", message->name);
        }
        else
        {
            /* 記録ずみ */
        }
        held->busyReported = true;
        held->highest = counter;
    }
    else
    {
        NotifyArrival(messageIndex);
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
        /* 問いを使う要求だけ、問いも認証の計算に入れる */
        const SecPdu_Freshness fresh = {.counter = counter,
                                        .challenge = (message->role == BSW_ROLE_COMMAND) ? challenge : NULL};
        SecPdu_Binding binding;
        Csm_AeadInput in = {.input = &data[SECPDU_COUNTER_LENGTH],
                            .inputLength = message->payloadLength,
                            .tag = &data[SECPDU_COUNTER_LENGTH + message->payloadLength]};

        SecPdu_Bind(message, &fresh, &binding);
        in.nonce = binding.nonce;
        in.aad = binding.aad;
        in.aadLength = binding.aadLength;
        if (Csm_AeadDecrypt(message->keyId, &in, payload) != E_OK)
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
        const SecPdu_ParseTable table = {.entries = ParseTable, .length = Bsw_Ecu.messageCount};
        const SecPdu_Frame frame = {.data = data, .canId = canId, .length = length};
        SecPdu_ParseResult parsed;

        /* 形を確かめてから、認証に進む。ここで断っても、カウンターは変えない */
        SecPdu_Parse(&table, &frame, &parsed);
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
    else
    {
        /* 準備ができていない。何も受け入れない */
    }
}

/* 認証に通ったフレームを、カウンターを保存できるまで持ち、届いた順に渡す（SWR-024） */
#include "SecPdu_Held.h"

#include <string.h>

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
static uint8_t HeldCount;
static bool DataDelivered; /* 起動してから、届いた周期より後で、SWC に渡した（捨てた）ことがある */
/* 最後に渡した（捨てた）周期。時計が一周して同じ番号になっても、鍵の更新が1周期遅れるだけ */
static uint32_t DeliveredTick;

static Std_ReturnType Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);
static bool IsForSwc(uint8_t messageIndex);
static void Discard(uint8_t messageIndex, const char *reason);
static void Enqueue(uint8_t messageIndex, uint64_t counter, bool dropped);
static bool Release(uint8_t messageIndex);
static void Reject(uint8_t messageIndex);
static void Finish(uint8_t messageIndex, bool stored);
static void NotifyArrival(uint8_t messageIndex);
static void ReportBusy(uint8_t messageIndex);
static bool IsReady(uint8_t messageIndex, NvM_Status status);
static void RemoveFirst(void);

/* 使い終わった中身を消す（新しい鍵が入ることがある）。
 * volatile がないと、この処理ごと最適化で消されうる（CERT C MSC06-C） */
void SecPdu_Wipe(uint8_t *data, uint32_t length)
{
    uint32_t i;
    volatile uint8_t *bytes;

    bytes = data;
    for (i = 0U; (i < length) && (data != NULL); i++)
    {
        bytes[i] = 0U;
    }
}

void SecPduHeld_Init(void)
{
    HeldCount = 0U;
    DataDelivered = false;
    SecPdu_Wipe((uint8_t *)Held, sizeof(Held));
}

void SecPduHeld_SetCounter(uint8_t messageIndex, uint64_t counter)
{
    Counter[messageIndex] = counter;
}

uint64_t SecPduHeld_GetLast(uint8_t messageIndex)
{
    const HeldFrame *held;

    held = &Held[messageIndex];
    return held->active ? held->highest : Counter[messageIndex]; /* 保存中の値とも比べる */
}

/* 認証に通った中身を、役割ごとの行き先に渡す。SWC に届くのは、問いのやり取りと鍵の更新でないものだけ */
static Std_ReturnType Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    const Bsw_MessageConfig *message;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    result = E_OK;
    if (payload == NULL)
    {
        result = E_NOT_OK;
    }
    else if (message->role == BSW_ROLE_START)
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
    Bsw_MessageRole role;

    role = Bsw_Messages[messageIndex].role;
    return (role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND);
}

/* 渡さずに捨てる。問いを待っている操作には、届かなかったことを伝える */
static void Discard(uint8_t messageIndex, const char *reason)
{
    const Bsw_MessageConfig *message;

    message = &Bsw_Messages[messageIndex];
    Dem_Report((reason != NULL) ? reason : "UNKNOWN", message->name);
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
    HeldFrame *held;

    held = &Held[messageIndex];
    held->counter = counter;
    held->highest = counter;
    held->tick = Os_GetTick();
    held->active = true;
    held->dropped = dropped;
    held->keyReplaced = false;
    held->busyReported = false;
    if (HeldCount < BSW_MAX_MESSAGES)
    {
        Order[HeldCount] = messageIndex;
        HeldCount++;
    }
    else
    {
        /* 起きない。メッセージごとに1つまでで、表の大きさは SecPdu_Init で確かめた */
    }
    /* 鍵の更新は問いで守られていない。前の値に戻ると再送が通るので、両方の欄に書く */
    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, counter,
                       Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE);
}

/* カウンターを保存できたフレームを渡す。遅すぎて渡さなかったら false。
 * 時計が一周しても、待った時間は正しい（符号なしの引き算の折り返しを、わざと使う）。
 * 例外は、保存が一周の時間より長く止まったとき（docs/standard/06-safety-and-security.md の「残るリスク」） */
static bool Release(uint8_t messageIndex)
{
    const HeldFrame *held;
    bool inTime;

    held = &Held[messageIndex];
    inTime = true;
    if (held->dropped)
    {
        /* 捨てたことは、届いたときに記録した */
    }
    else if (held->keyReplaced)
    {
        Discard(messageIndex, "KEY_REPLACED");
    }
    else if ((Os_GetTick() - held->tick) >= Bsw_Ecu.holdLimitTicks)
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
    const HeldFrame *held;

    held = &Held[messageIndex];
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
    HeldFrame *held;
    bool newerDropped;
    bool inTime;

    held = &Held[messageIndex];
    newerDropped = (held->highest > held->counter); /* 待つ間に、次のフレームを捨てた */
    inTime = true;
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
    SecPdu_Wipe(held->payload, sizeof(held->payload));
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

/* 先頭のフレームを、この周期に片付けてよいか */
static bool IsReady(uint8_t messageIndex, NvM_Status status)
{
    bool sameTick;

    sameTick = DataDelivered && (DeliveredTick == Os_GetTick());
    return (status != NVM_BUSY) && ((!sameTick) || (Bsw_Messages[messageIndex].role != BSW_ROLE_KEY_UPDATE));
}

/* 届いた順の列から、先頭を外す */
static void RemoveFirst(void)
{
    uint8_t i;

    for (i = 1U; i < HeldCount; i++)
    {
        Order[i - 1U] = Order[i];
    }
    HeldCount = (uint8_t)(HeldCount - 1U);
}

/* 保存が終わった分を、届いた順に渡す。後から届いた解錠の要求が、先に届いた車速や鍵の更新を追い越さない。
 * 前の周期までに届いた車速などを渡した（捨てた）周期では、鍵の更新は次の周期まで待つ。SWC が新しい車速で、
 * 車の状態を知らせ直すため（同じ周期に届いた車速は、まだ使わない。SWR-036）。
 * 1周期に何度も呼ばれる（フレームが届くたび）ので、渡したことは周期の番号で覚える */
void SecPdu_MainFunction(void)
{
    uint8_t done;
    bool ready;

    ready = true;
    /* 持つのはメッセージごとに1つまでなので、この回数で足りる。残っても、次の周期に続ける */
    for (done = 0U; (done < BSW_MAX_MESSAGES) && (HeldCount > 0U) && ready; done++)
    {
        uint8_t first;
        NvM_Status status;

        first = Order[0];
        status = NvM_GetStatus(Bsw_Messages[first].dataId);
        ready = IsReady(first, status);
        if (ready)
        {
            bool waited;

            waited = (Held[first].tick != Os_GetTick());
            RemoveFirst();
            Finish(first, status == NVM_DONE);
            if (waited && IsForSwc(first))
            {
                DataDelivered = true;
                DeliveredTick = Os_GetTick();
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
    uint8_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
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
    const Bsw_MessageConfig *message;

    message = &Bsw_Messages[messageIndex];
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

/* 待つ間に次のフレームを捨てたことを、1回だけ記録する */
static void ReportBusy(uint8_t messageIndex)
{
    if (!Held[messageIndex].busyReported)
    {
        Dem_Report("NVM_BUSY", Bsw_Messages[messageIndex].name);
        Held[messageIndex].busyReported = true;
    }
    else
    {
        /* 記録ずみ */
    }
}

/* 届いた時点で決めることを決めてから、カウンターの保存を頼む */
void SecPduHeld_Add(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    HeldFrame *held;

    held = &Held[messageIndex];
    if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)
    {
        /* 認証に通った要求1回で使い終わる。このあと断っても、同じ問いで試し直させない */
        Challenge_Use(messageIndex);
    }
    else
    {
        /* 問いを使わない */
    }
    if (payload == NULL)
    {
        /* 起きない。SecPdu.c は、いつも復号した中身を渡す */
    }
    else if (held->active)
    {
        /* 前のフレームの保存が終わっていない。ためると、古い値があとから届くので捨てる */
        ReportBusy(messageIndex);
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

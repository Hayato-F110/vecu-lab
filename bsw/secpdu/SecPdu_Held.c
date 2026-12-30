/* 認証に通ったフレームを、カウンターを保存できるまで持ち、届いた順に渡す（SWR-024） */
#include "SecPdu_Held.h"

#include <stddef.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Dem.h"
#include "KeyM.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "SecPdu_Bind.h"

/* 認証に通り、カウンターの保存を待っているフレーム。メッセージごとに1つまで */
typedef struct
{
    uint64_t counter;
    uint64_t highest; /* 認証に通った、いちばん大きい番号。待つ間に捨てたフレームも含む */
    uint32_t tick;    /* 届いた時刻 */
    uint8_t payload[BSW_MAX_PAYLOAD];
    bool active;
    bool dropped; /* 捨てたフレーム。番号を覚えるだけで、中身は渡さない */
    bool busyReported;
} HeldFrame;

static uint64_t AcceptedCounters[BSW_MAX_MESSAGES]; /* 受けるメッセージだけ：最後に受け入れた値 */
static HeldFrame HeldFrames[BSW_MAX_MESSAGES];
#define HELD_LENGTH ((uint32_t)sizeof(HeldFrames))
static uint8_t Order[BSW_MAX_MESSAGES]; /* HeldFrames の番号を、届いた順に並べる */
static uint8_t HeldCount;
static bool DataDelivered; /* 起動してから、届いた周期より後で、SWC に渡した（捨てた）ことがある */
/* 最後に渡した（捨てた）周期。時計が一周して同じ番号になっても、鍵の更新が1周期遅れるだけ */
static uint32_t DeliveredTick;

static Std_ReturnType Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);
static bool IsForSwc(uint8_t messageIndex);
static void Discard(uint8_t messageIndex, const char *reason);
static void Enqueue(uint8_t messageIndex, uint64_t counter, bool dropped);
static void Drop(uint8_t messageIndex, const char *reason);
static void DropLate(void);
static void Release(uint8_t messageIndex);
static void Reject(uint8_t messageIndex);
static void TellLost(uint8_t messageIndex, bool lost);
static void Finish(uint8_t messageIndex, bool stored);
static void NotifyArrival(uint8_t messageIndex);
static void ReportBusy(uint8_t messageIndex);
static bool IsReady(uint8_t messageIndex, NvM_Status status);
static void RemoveFirst(void);
static void FinishFirst(uint8_t messageIndex, bool stored);
static bool TryFirst(void);

void SecPduHeld_Init(void)
{
    HeldCount = 0U;
    DataDelivered = false;
    SecPdu_Wipe((uint8_t *)HeldFrames, HELD_LENGTH);
}

void SecPduHeld_SetCounter(uint8_t messageIndex, uint64_t counter)
{
    AcceptedCounters[messageIndex] = counter;
}

uint64_t SecPduHeld_GetLast(uint8_t messageIndex)
{
    const HeldFrame *held;
    uint64_t last;

    held = &HeldFrames[messageIndex];
    last = AcceptedCounters[messageIndex];
    if (held->active == true)
    {
        last = held->highest; /* 保存中の値とも比べる */
    }
    else
    {
        /* 保存を待つフレームはない */
    }
    return last;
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
    bool forSwc;

    role = Bsw_Messages[messageIndex].role;
    forSwc = (role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND);
    return forSwc;
}

/* 渡さずに捨てる。問いを待っている操作には、届かなかったことを伝える */
static void Discard(uint8_t messageIndex, const char *reason)
{
    const Bsw_MessageConfig *message;

    message = &Bsw_Messages[messageIndex];
    if (reason != NULL)
    {
        Dem_Report(reason, message->name);
    }
    else
    {
        Dem_Report("UNKNOWN", message->name); /* 起きない。呼ぶ側は、いつも理由を渡す */
    }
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
    bool both;

    held = &HeldFrames[messageIndex];
    held->counter = counter;
    held->highest = counter;
    held->tick = Os_GetTick();
    held->active = true;
    held->dropped = dropped;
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
    both = (Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE);
    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, counter, both);
}

/* 待っているフレームを、その場で捨てる。番号の保存は続ける（流されても断れるように） */
static void Drop(uint8_t messageIndex, const char *reason)
{
    HeldFrame *held;

    held = &HeldFrames[messageIndex];
    Discard(messageIndex, reason);
    SecPdu_Wipe(held->payload, BSW_MAX_PAYLOAD);
    held->dropped = true;
}

/* 保存が間に合わなかったフレームを、期限の周期に捨てる。渡すときには、時刻を見ない。
 * 毎周期見るので、待った時間が時計の一周に届く前に、必ず捨てる */
static void DropLate(void)
{
    uint32_t now;
    uint8_t i;

    now = Os_GetTick();
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        uint32_t waited;
        bool late;

        waited = now - HeldFrames[i].tick;
        late = HeldFrames[i].active && (!HeldFrames[i].dropped) && (waited >= Bsw_Ecu.holdLimitTicks);
        if (late == true)
        {
            Drop(i, "NVM_LATE");
            TellLost(i, true);
        }
        else
        {
            /* 待っていないか、もう捨てたか、まだ時間内 */
        }
    }
}

/* カウンターを保存できたフレームを渡す */
static void Release(uint8_t messageIndex)
{
    const HeldFrame *held;
    Std_ReturnType result;

    held = &HeldFrames[messageIndex];
    result = E_OK;
    if (held->dropped == true)
    {
        /* 捨てたことは、捨てたときに記録した */
    }
    else
    {
        result = Deliver(messageIndex, held->counter, held->payload);
    }
    if (result != E_OK)
    {
        Dem_Report("PAYLOAD_INVALID", Bsw_Messages[messageIndex].name);
    }
    else
    {
        /* 渡したか、もう捨てた */
    }
}

/* カウンターを保存できなかったフレームを断る。
 * 覚えられないまま受け入れると、再起動のあとに同じフレームを受け入れてしまう */
static void Reject(uint8_t messageIndex)
{
    const HeldFrame *held;

    held = &HeldFrames[messageIndex];
    Discard(messageIndex, "NVM_WRITE_FAILED");
    if (held->dropped == true)
    {
        AcceptedCounters[messageIndex] = held->counter; /* 捨てたフレームは、少なくとも動いている間は断る */
    }
    else
    {
        /* カウンターを進めない。送り直したフレームを、もう一度確かめられる */
    }
}

/* 新しい値を捨てたことを、SWC に伝える */
static void TellLost(uint8_t messageIndex, bool lost)
{
    bool forSwc;
    bool tell;

    forSwc = IsForSwc(messageIndex);
    tell = lost && forSwc;
    if (tell == true)
    {
        /* 新しい車速があったと分かっているので、前の「停車中」で解錠・鍵の更新をさせない */
        Rte_OnMessageLost(messageIndex);
    }
    else
    {
        /* 新しい値を捨てていないか、SWC が使わないメッセージ */
    }
}

/* 保存が終わったフレームを片付ける。渡すのは、保存できたときだけ */
static void Finish(uint8_t messageIndex, bool stored)
{
    HeldFrame *held;
    bool newerDropped;

    held = &HeldFrames[messageIndex];
    newerDropped = (held->highest > held->counter); /* 待つ間に、次のフレームを捨てた */
    held->active = false;
    if (stored == false)
    {
        Reject(messageIndex);
    }
    else
    {
        /* カウンターを進めるのは、認証に通ったあとだけ（偽の大きな値で正規の要求を締め出させない） */
        AcceptedCounters[messageIndex] = held->counter;
        Release(messageIndex);
    }
    SecPdu_Wipe(held->payload, BSW_MAX_PAYLOAD);
    TellLost(messageIndex, newerDropped);
    if (newerDropped == true)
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
    uint32_t now;
    bool sameTick;
    bool mustWait;
    bool ready;

    now = Os_GetTick();
    sameTick = DataDelivered && (DeliveredTick == now);
    mustWait = sameTick && (Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE);
    ready = (status != NVM_BUSY) && (!mustWait);
    return ready;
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

/* 先頭のフレームを列から外して片付け、前の周期までに届いた値を渡した（捨てた）ことを覚える */
static void FinishFirst(uint8_t messageIndex, bool stored)
{
    uint32_t now;
    bool forSwc;
    bool older;

    now = Os_GetTick();
    forSwc = IsForSwc(messageIndex);
    older = forSwc && (HeldFrames[messageIndex].tick != now); /* 片付けると、届いた時刻が替わることがある */
    RemoveFirst();
    Finish(messageIndex, stored);
    if (older == true)
    {
        DataDelivered = true;
        DeliveredTick = now;
    }
    else
    {
        /* この周期に届いた値か、SWC が使わないもの。鍵の更新を待たせない */
    }
}

/* 先頭のフレームを片付けたら true。待つフレームがないか、まだ渡せなければ false */
static bool TryFirst(void)
{
    uint8_t first;
    NvM_Status status;
    bool stored;
    bool ready;

    first = Order[0];
    status = NVM_BUSY;
    ready = false;
    if (HeldCount > 0U)
    {
        status = NvM_GetStatus(Bsw_Messages[first].dataId);
        ready = IsReady(first, status);
    }
    else
    {
        /* 待つフレームはない */
    }
    stored = (status == NVM_DONE);
    if (ready == true)
    {
        FinishFirst(first, stored);
    }
    else
    {
        /* 先頭がまだ渡せない。追い越さないよう、後ろも次の周期まで待つ */
    }
    return ready;
}

/* 保存が終わった分を、届いた順に渡す。後から届いた解錠の要求が、先に届いた車速や鍵の更新を追い越さない。
 * 前の周期までに届いた車速などを渡した（捨てた）周期では、鍵の更新は次の周期まで待つ。SWC が新しい車速で、
 * 車の状態を知らせ直すため（同じ周期に届いた車速は、まだ使わない。SWR-036）。
 * 1周期に何度も呼ばれる（フレームが届くたび）ので、渡したことは周期の番号で覚える */
void SecPdu_MainFunction(void)
{
    uint8_t done;
    bool more;

    DropLate(); /* 渡すより先に見る。同じ周期に保存が終わった古いフレームを、渡さない */
    more = true;
    /* 持つのはメッセージごとに1つまでなので、この回数で足りる。残っても、次の周期に続ける */
    for (done = 0U; done < BSW_MAX_MESSAGES; done++)
    {
        if (more == true)
        {
            more = TryFirst();
        }
        else
        {
            /* 残りは、次の周期 */
        }
    }
}

/* 捨てたことを SWC に伝えない（TellLost）。車速の鍵は替えられないため。替えられるようにするなら、伝えること
 */
void SecPdu_DropHeld(uint8_t keyId)
{
    uint8_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        bool affected;

        affected = HeldFrames[i].active && (!HeldFrames[i].dropped) && (Bsw_Messages[i].keyId == keyId);
        if (affected == true)
        {
            Drop(i, "KEY_REPLACED");
        }
        else
        {
            /* 待っていないか、もう捨てたか、別の鍵で守られたフレーム */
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
    if (HeldFrames[messageIndex].busyReported == false)
    {
        Dem_Report("NVM_BUSY", Bsw_Messages[messageIndex].name);
        HeldFrames[messageIndex].busyReported = true;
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

    held = &HeldFrames[messageIndex];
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
    else if (held->active == true)
    {
        /* 前のフレームの保存が終わっていない。ためると、古い値があとから届くので捨てる */
        ReportBusy(messageIndex);
        held->highest = counter;
    }
    else
    {
        NotifyArrival(messageIndex);
        (void)memcpy(held->payload, payload, BSW_MAX_PAYLOAD);
        Enqueue(messageIndex, counter, false);
        SecPdu_MainFunction();
    }
}

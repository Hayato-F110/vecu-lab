/* 認証に通ったフレームを、カウンターを保存できるまで持ち、届いた順に渡す（SWR-024） */
#include "SecPdu_Held.h"

#include <stddef.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Dem.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "SecPdu_Bind.h"
#include "SecPdu_Queue.h"
#include "SecPdu_Route.h"

/* 問いが相手に届いて読まれるまでの周期。保存が終わるのが、これより期限に近いと、返した問いは
 * 相手の期限に間に合わないことがある */
#define ANSWER_MARGIN_TICKS (3U)

/* 認証に通り、カウンターの保存を待っているフレーム。メッセージごとに1つまで */
typedef struct
{
    uint64_t counter;
    uint64_t highest; /* 認証に通った、いちばん大きい番号。待つ間に捨てたフレームも含む */
    uint32_t tick;    /* 届いた時刻 */
    uint8_t payload[BSW_MAX_PAYLOAD];
    uint8_t active;
    uint8_t dropped; /* 捨てたフレーム。番号を覚えるだけで、中身は渡さない */
    uint8_t busyReported;
    uint8_t firstSeen; /* 起動してから初めて届いた番号 */
} HeldFrame;

static void Discard(uint8_t messageIndex);
static void Enqueue(uint8_t messageIndex, uint64_t counter, uint8_t dropped);
static void Drop(uint8_t messageIndex);
static void DropLate(void);
static void Release(uint8_t messageIndex);
static void Reject(uint8_t messageIndex);
static void TellLost(uint8_t messageIndex);
static void TellAnsweredLate(uint8_t messageIndex);
static uint8_t IsNewerDropped(uint8_t messageIndex);
static void FinishFrame(uint8_t messageIndex, uint8_t stored);
static void ReportBusy(uint8_t messageIndex);
static uint8_t IsReady(uint8_t messageIndex, NvM_Status status);
static void FinishFirst(uint8_t messageIndex, uint8_t stored);
static uint8_t TryFirst(void);

static uint64_t AcceptedCounters[BSW_MAX_MESSAGES]; /* 受けるメッセージだけ：最後に受け入れた値 */
static HeldFrame HeldFrames[BSW_MAX_MESSAGES];
static uint8_t DataDelivered; /* 起動してから、届いた周期より後で、SWC に渡した（捨てた）ことがある */
/* 最後に渡した（捨てた）周期。時計が一周して同じ番号になっても、鍵の更新が1周期遅れるだけ */
static uint32_t DeliveredTick;

void SecPduHeld_Init(void)
{
    uint32_t length;

    SecPduQueue_Init();
    DataDelivered = FALSE;
    length = (uint32_t)sizeof(HeldFrames);
    SecPdu_Wipe((uint8_t *)HeldFrames, length);
}

void SecPduHeld_SetCounter(uint8_t messageIndex, uint64_t counter)
{
    AcceptedCounters[messageIndex] = counter;
    SecPduRoute_SetSeen(messageIndex, counter);
}

uint64_t SecPduHeld_GetLast(uint8_t messageIndex)
{
    const HeldFrame *held;
    uint64_t last;

    held = &HeldFrames[messageIndex];
    last = AcceptedCounters[messageIndex];
    if (held->active == TRUE)
    {
        last = held->highest; /* 保存中の値とも比べる */
    }
    else
    {
        /* 保存を待つフレームはない */
    }
    return last;
}

/* 渡さずに捨てる。問いを待っている操作には、届かなかったことを伝える。理由は、呼ぶ側が先に記録する */
static void Discard(uint8_t messageIndex)
{
    const Bsw_MessageConfig *message;

    message = &Bsw_Messages[messageIndex];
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
static void Enqueue(uint8_t messageIndex, uint64_t counter, uint8_t dropped)
{
    HeldFrame *held;
    uint8_t both;

    held = &HeldFrames[messageIndex];
    held->counter = counter;
    held->highest = counter;
    held->tick = Os_GetTick();
    held->active = TRUE;
    held->dropped = dropped;
    held->busyReported = FALSE;
    SecPduQueue_Add(messageIndex);
    /* 鍵の更新は問いで守られていない。前の値に戻ると再送が通るので、両方の欄に書く */
    if (Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE)
    {
        both = TRUE;
    }
    else
    {
        both = FALSE;
    }
    NvM_RequestCounter(Bsw_Messages[messageIndex].dataId, counter, both);
}

/* 待っているフレームを、その場で捨てる。番号の保存は続ける（流されても断れるように） */
static void Drop(uint8_t messageIndex)
{
    HeldFrame *held;

    held = &HeldFrames[messageIndex];
    Discard(messageIndex);
    SecPdu_Wipe(held->payload, BSW_MAX_PAYLOAD);
    held->dropped = TRUE;
}

/* 保存が間に合わなかったフレームを、期限の周期に捨てる。渡すときには、時刻を見ない。
 * 毎周期見るので、待った時間が時計の一周に届く前に、必ず捨てる */
static void DropLate(void)
{
    uint32_t now;
    uint32_t waited;
    uint8_t i;

    now = Os_GetTick();
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        waited = now - HeldFrames[i].tick;
        if ((HeldFrames[i].active == TRUE) && (HeldFrames[i].dropped == FALSE) &&
            (waited >= Bsw_Ecu.holdLimitTicks))
        {
            Dem_Report(DEM_NVM_LATE, Bsw_Messages[i].name);
            Drop(i);
            SecPduRoute_NotifyUnanswered(i, HeldFrames[i].firstSeen);
            TellLost(i);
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
    if (held->dropped == TRUE)
    {
        /* 捨てたことは、捨てたときに記録した */
    }
    else
    {
        result = SecPduRoute_Deliver(messageIndex, held->counter, held->payload);
        TellAnsweredLate(messageIndex);
    }
    if (result != E_OK)
    {
        Dem_Report(DEM_PAYLOAD_INVALID, Bsw_Messages[messageIndex].name);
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
    Dem_Report(DEM_NVM_WRITE_FAILED, Bsw_Messages[messageIndex].name);
    Discard(messageIndex);
    if (held->dropped == TRUE)
    {
        AcceptedCounters[messageIndex] = held->counter; /* 捨てたフレームは、少なくとも動いている間は断る */
    }
    else
    {
        /* カウンターを進めない。送り直したフレームを、もう一度確かめられる */
        SecPduRoute_NotifyUnanswered(messageIndex, held->firstSeen);
    }
}

/* 保存が期限の間際に終わると、問いを返しても間に合わない。答えが来ないのは、この ECU の都合（SWR-051） */
static void TellAnsweredLate(uint8_t messageIndex)
{
    uint32_t now;
    uint32_t waited;

    now = Os_GetTick();
    waited = now - HeldFrames[messageIndex].tick;
    /* 期限に届いたフレームは DropLate が先に捨てるので、足しても一周しない */
    if ((waited + ANSWER_MARGIN_TICKS) >= Bsw_Ecu.holdLimitTicks)
    {
        SecPduRoute_NotifyUnanswered(messageIndex, HeldFrames[messageIndex].firstSeen);
    }
    else
    {
        /* 問いは、相手の期限に間に合う */
    }
}

/* 新しい値を捨てたことを、SWC に伝える */
static void TellLost(uint8_t messageIndex)
{
    uint8_t forSwc;

    forSwc = SecPduRoute_IsForSwc(messageIndex);
    if (forSwc == TRUE)
    {
        /* 新しい車速があったと分かっているので、前の「停車中」で解錠・鍵の更新をさせない */
        Rte_OnMessageLost(messageIndex);
    }
    else
    {
        /* SWC が使わないメッセージ */
    }
}

/* 待つ間に、次のフレームを捨てたか */
static uint8_t IsNewerDropped(uint8_t messageIndex)
{
    uint8_t dropped;

    if (HeldFrames[messageIndex].highest > HeldFrames[messageIndex].counter)
    {
        dropped = TRUE;
    }
    else
    {
        dropped = FALSE;
    }
    return dropped;
}

/* 保存が終わったフレームを片付ける。渡すのは、保存できたときだけ */
static void FinishFrame(uint8_t messageIndex, uint8_t stored)
{
    HeldFrame *held;
    uint8_t newerDropped;

    held = &HeldFrames[messageIndex];
    newerDropped = IsNewerDropped(messageIndex);
    held->active = FALSE;
    if (stored == FALSE)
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
    if (newerDropped == TRUE)
    {
        TellLost(messageIndex);
        /* 待つ間に捨てたフレームの番号も覚える。録っておいて、あとで流しても通らない */
        Enqueue(messageIndex, held->highest, TRUE);
    }
    else
    {
        /* 待つ間に捨てたフレームはない */
    }
}

/* 先頭のフレームを、この周期に片付けてよいか */
static uint8_t IsReady(uint8_t messageIndex, NvM_Status status)
{
    uint32_t now;
    uint8_t ready;

    now = Os_GetTick();
    /* 保存が終わるまで待つ。鍵の更新は、渡したばかりの車速で、SWC が車の状態を知らせ直すまでも待つ */
    if ((status == NVM_BUSY) || ((DataDelivered == TRUE) && (DeliveredTick == now) &&
                                 (Bsw_Messages[messageIndex].role == BSW_ROLE_KEY_UPDATE)))
    {
        ready = FALSE;
    }
    else
    {
        ready = TRUE;
    }
    return ready;
}

/* 先頭のフレームを列から外して片付け、前の周期までに届いた値を渡した（捨てた）ことを覚える */
static void FinishFirst(uint8_t messageIndex, uint8_t stored)
{
    uint32_t now;
    uint8_t forSwc;
    uint8_t older;

    now = Os_GetTick();
    forSwc = SecPduRoute_IsForSwc(messageIndex);
    /* 片付けると、届いた時刻が替わることがあるので、先に見る */
    if ((forSwc == TRUE) && (HeldFrames[messageIndex].tick != now))
    {
        older = TRUE;
    }
    else
    {
        older = FALSE;
    }
    SecPduQueue_RemoveFirst();
    FinishFrame(messageIndex, stored);
    if (older == TRUE)
    {
        DataDelivered = TRUE;
        DeliveredTick = now;
    }
    else
    {
        /* この周期に届いた値か、SWC が使わないもの。鍵の更新を待たせない */
    }
}

/* 先頭のフレームを片付けたら TRUE。待つフレームがないか、まだ渡せなければ FALSE */
static uint8_t TryFirst(void)
{
    uint8_t first;
    uint8_t empty;
    NvM_Status status;
    uint8_t stored;
    uint8_t ready;

    first = SecPduQueue_GetFirst();
    empty = SecPduQueue_IsEmpty();
    status = NVM_BUSY;
    ready = FALSE;
    if (empty == FALSE)
    {
        status = NvM_GetStatus(Bsw_Messages[first].dataId);
        ready = IsReady(first, status);
    }
    else
    {
        /* 待つフレームはない */
    }
    if (status == NVM_DONE)
    {
        stored = TRUE;
    }
    else
    {
        stored = FALSE;
    }
    if (ready == TRUE)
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
    uint8_t more;

    DropLate(); /* 渡すより先に見る。同じ周期に保存が終わった古いフレームを、渡さない */
    more = TRUE;
    /* 持つのはメッセージごとに1つまでなので、この回数で足りる。残っても、次の周期に続ける */
    for (done = 0U; done < BSW_MAX_MESSAGES; done++)
    {
        if (more == TRUE)
        {
            more = TryFirst();
        }
        else
        {
            /* 残りは、次の周期 */
        }
    }
}

/* 捨てたことを SWC に伝えない。車速の鍵は替えられないため。替えられるようにするなら、TellLost で伝える */
void SecPdu_DropHeld(uint8_t keyId)
{
    uint8_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if ((HeldFrames[i].active == TRUE) && (HeldFrames[i].dropped == FALSE) &&
            (Bsw_Messages[i].keyId == keyId))
        {
            Dem_Report(DEM_KEY_REPLACED, Bsw_Messages[i].name);
            Drop(i);
        }
        else
        {
            /* 待っていないか、もう捨てたか、別の鍵で守られたフレーム */
        }
    }
}

/* 待つ間に次のフレームを捨てたことを、1回だけ記録する */
static void ReportBusy(uint8_t messageIndex)
{
    if (HeldFrames[messageIndex].busyReported == FALSE)
    {
        Dem_Report(DEM_NVM_BUSY, Bsw_Messages[messageIndex].name);
        HeldFrames[messageIndex].busyReported = TRUE;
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
    uint8_t firstSeen;

    held = &HeldFrames[messageIndex];
    firstSeen = SecPduRoute_IsFirstSeen(messageIndex, counter);
    if (Bsw_Messages[messageIndex].role == BSW_ROLE_COMMAND)
    {
        /* 認証に通った要求1回で使い終わる。このあと断っても、同じ問いで試し直させない */
        Challenge_Use(messageIndex);
    }
    else
    {
        /* 問いを使わない */
    }
    /* 保存の結果は待たない。保存の故障は、この ECU の故障 */
    SecPduRoute_NotifyAlive(messageIndex, firstSeen);
    if (payload == NULL)
    {
        /* 起きない。SecPdu.c は、いつも復号した中身を渡す */
    }
    else if (held->active == TRUE)
    {
        /* 前のフレームの保存が終わっていない。ためると、古い値があとから届くので捨てる */
        ReportBusy(messageIndex);
        SecPduRoute_NotifyUnanswered(messageIndex, firstSeen);
        held->highest = counter;
    }
    else
    {
        SecPduRoute_NotifyArrival(messageIndex);
        (void)memcpy(held->payload, payload, BSW_MAX_PAYLOAD);
        held->firstSeen = firstSeen;
        Enqueue(messageIndex, counter, FALSE);
        SecPdu_MainFunction();
    }
}

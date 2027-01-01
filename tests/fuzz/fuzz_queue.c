/* 模型：認証に通ったフレームが、番号の保存を待つ列（SWR-024） */
#include <string.h>

#include "fuzz_model.h"

#define PENDING_SIZE (88U)
#define JUDGEMENT_SIZE (56U)
/* 1回に片付ける上限。1つの番号につき、フレームと、捨てたフレームの番号の、2つまで */
#define MAX_DRAIN (16U)

_Static_assert(PENDING_SIZE == (sizeof(PendingFrame)), "PENDING_SIZE の値");
_Static_assert(JUDGEMENT_SIZE == (sizeof(Judgement)), "JUDGEMENT_SIZE の値");
_Static_assert(MAX_DRAIN == (BSW_MAX_MESSAGES + BSW_MAX_MESSAGES), "MAX_DRAIN の値");

static PendingFrame *Find(uint8_t index);
static uint8_t GoesToSwc(uint8_t index);
static void ExpectDiscard(uint8_t index, const char *reason);
static void ExpectLost(uint8_t index);
static void HoldNewer(PendingFrame pending);
static void SawWait(uint32_t waited);
static void ExpectDrop(PendingFrame *pending, const char *reason);
static void ExpectLate(void);
static void ExpectSaved(const PendingFrame *pending);
static void ExpectFinish(const PendingFrame *pending);
static uint8_t TakeFirst(PendingFrame *first);
static void NoteWaited(uint8_t waited);

static PendingFrame *Find(uint8_t index)
{
    Model *model;
    PendingFrame *found;
    uint32_t i;

    model = Fuzz_EditModel();
    found = NULL;
    for (i = 0U; i < model->queueCount; i++)
    {
        if (model->queue[i].judged.index == index)
        {
            found = &model->queue[i];
        }
        else
        {
            /* 別のメッセージ */
        }
    }
    return found;
}

/* 前の分の保存を待つ間に、新しいフレームが届いた。番号だけを覚えて捨てる */
void Fuzz_DropNewer(Judgement judged)
{
    PendingFrame *pending;
    uint8_t given;

    pending = Find(judged.index);
    if (pending != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    pending->highest = judged.counter;
    if (pending->busyReported == FALSE)
    {
        pending->busyReported = TRUE;
        Fuzz_ExpectEvent("NVM_BUSY", Bsw_Messages[judged.index].name);
    }
    else
    {
        /* 1つの保存につき、1回だけ記録する */
    }
}

const PendingFrame *Fuzz_FindPending(uint8_t index)
{
    const PendingFrame *found;

    found = Find(index);
    return found;
}

uint64_t Fuzz_LastCounter(uint8_t index)
{
    const Model *model;
    const PendingFrame *pending;
    uint64_t result;

    model = Fuzz_GetModel();
    pending = Find(index);
    result = model->counter[index];
    if (pending != NULL)
    {
        result = pending->highest;
    }
    else
    {
        /* 待っているものはない */
    }
    return result;
}

static uint8_t GoesToSwc(uint8_t index)
{
    uint8_t result;
    Bsw_MessageRole role;

    role = Bsw_Messages[index].role;
    if ((role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

void Fuzz_SettlePending(PendingFrame pending)
{
    Model *model;

    model = Fuzz_EditModel();
    if (pending.fails == FALSE)
    {
        model->stored[pending.judged.index] = pending.judged.counter;
        model->exists[pending.judged.index] = TRUE;
    }
    else
    {
        /* 前の値が残る */
    }
}

void Fuzz_SettleQueue(void)
{
    Model *model;
    PendingFrame *pending;
    uint32_t i;
    uint8_t settles;

    model = Fuzz_EditModel();
    for (i = 0U; i < model->queueCount; i++)
    {
        pending = &model->queue[i];
        if (pending->waited < pending->delay)
        {
            pending->waited++;
            if (pending->waited == pending->delay)
            {
                settles = TRUE;
            }
            else
            {
                settles = FALSE;
            }
        }
        else
        {
            settles = FALSE; /* 保存は終わり、順番を待っている */
        }
        if (settles == TRUE)
        {
            Fuzz_SettlePending(*pending);
        }
        else
        {
            /* まだ終わらないか、もう終わった */
        }
    }
}

/* 番号の保存を頼み、列の最後に並べる */
void Fuzz_ExpectHold(Judgement judged, uint8_t dropped)
{
    const World *world;
    Model *model;
    PendingFrame *pending;
    Item *item;
    uint8_t fits;

    world = Fuzz_GetWorld();
    model = Fuzz_EditModel();
    if (model->queueCount < BSW_MAX_MESSAGES)
    {
        fits = TRUE;
    }
    else
    {
        fits = FALSE;
    }
    Fuzz_Require(fits);
    pending = &model->queue[model->queueCount];
    model->queueCount = Fuzz_Next(model->queueCount);
    (void)memset(pending, 0, PENDING_SIZE);
    pending->judged = judged;
    pending->highest = judged.counter;
    pending->tick = world->tick;
    pending->delay = world->saveDelay[judged.index];
    if ((world->saveFails[judged.index] == TRUE) || (world->fail.counter == TRUE))
    {
        pending->fails = TRUE;
    }
    else
    {
        pending->fails = FALSE;
    }
    pending->motion = model->motion;
    pending->dropped = dropped;
    item = Fuzz_AddExpected(ITEM_COUNTER);
    item->id = Bsw_Messages[judged.index].dataId;
    item->value = judged.counter;
    if ((uint8_t)(Bsw_Messages[judged.index].role == BSW_ROLE_KEY_UPDATE)) /* SWR-013 */
    {
        item->length = TRUE;
    }
    else
    {
        item->length = FALSE;
    }
    if (pending->waited >= pending->delay)
    {
        Fuzz_SettlePending(*pending);
    }
    else
    {
        /* delay 周期のあとに終わる */
    }
}

static void ExpectDiscard(uint8_t index, const char *reason)
{
    Model *model;
    uint8_t command;
    uint8_t given;

    if (reason != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    Fuzz_ExpectEvent(reason, Bsw_Messages[index].name);
    if (Bsw_Messages[index].role == BSW_ROLE_CHALLENGE)
    {
        model = Fuzz_EditModel();
        command = Fuzz_CommandOf(index);
        model->exchange[command].arrived = FALSE; /* 待ち時間が過ぎたら、時間切れになる */
    }
    else
    {
        /* 問いではない */
    }
}

/* 新しい値を渡せなかった。SWC が使うものなら、前の値を「分からない」にさせる */
static void ExpectLost(uint8_t index)
{
    Item *item;
    uint8_t isForSwc;
    uint8_t isSpeed;

    isForSwc = GoesToSwc(index);
    isSpeed = Fuzz_IsSpeed(index);
    if (isForSwc == TRUE)
    {
        item = Fuzz_AddExpected(ITEM_LOST);
        item->id = index;
        if (isSpeed == TRUE)
        {
            Fuzz_Saw("SPEED_LOST");
        }
        else
        {
            /* 解錠の要求 */
        }
    }
    else
    {
        /* SWC は使わない */
    }
}

static void SawWait(uint32_t waited)
{
    if (waited > 0U)
    {
        Fuzz_Saw("DELIVERED_AFTER_WAIT");
    }
    else
    {
        /* 届いた周期のうちに渡す */
    }
}

/* 待っているフレームを、その場で捨てる。番号の保存は続ける */
static void ExpectDrop(PendingFrame *pending, const char *reason)
{
    uint8_t given;

    given = (pending != NULL) && (reason != NULL);
    Fuzz_Require(given);
    pending->dropped = TRUE;
    ExpectDiscard(pending->judged.index, reason);
}

/* 鍵が替わった周期に、その鍵で守ったフレームを捨てる（SWR-033） */
void Fuzz_ExpectReplaced(uint8_t keyId)
{
    PendingFrame *pending;
    uint8_t i;
    uint8_t affected;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        pending = Find(i);
        affected = (pending != NULL) && (Bsw_Messages[i].keyId == keyId);
        affected = affected && (pending->dropped == FALSE);
        if (affected == TRUE)
        {
            ExpectDrop(pending, "KEY_REPLACED");
        }
        else
        {
            /* 待っていないか、もう捨てたか、別の鍵 */
        }
    }
}

/* 期限の周期に、保存が間に合わなかったフレームを捨てる（SWR-024） */
static void ExpectLate(void)
{
    const World *world;
    PendingFrame *pending;
    uint8_t i;
    uint8_t late;

    world = Fuzz_GetWorld();
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        pending = Find(i);
        late = (pending != NULL);
        late = late && (pending->dropped == FALSE) && ((world->tick - pending->tick) >= HOLD_CYCLES);
        if (late == TRUE)
        {
            ExpectDrop(pending, "NVM_LATE");
            ExpectLost(i);
        }
        else
        {
            /* 待っていないか、もう捨てたか、まだ時間内 */
        }
    }
}

/* 保存できた。まだ捨てていなければ、渡す */
static void ExpectSaved(const PendingFrame *pending)
{
    Model *model;
    const World *world;
    uint8_t index;
    uint32_t waited;
    uint8_t given;

    if (pending != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    index = pending->judged.index;
    waited = world->tick - pending->tick;
    model->counter[index] = pending->judged.counter;
    if (pending->dropped == TRUE)
    {
        Fuzz_Saw("DROPPED_COUNTER_SAVED");
    }
    else
    {
        SawWait(waited);
        Fuzz_ExpectDelivery(pending);
    }
}

/* 待つ間に捨てたフレームの番号も、保存する */
static void HoldNewer(PendingFrame pending)
{
    static Judgement number;

    (void)memset(&number, 0, JUDGEMENT_SIZE);
    number.verdict = ACCEPT;
    number.index = pending.judged.index;
    number.counter = pending.highest;
    if (number.counter > pending.judged.counter)
    {
        Fuzz_ExpectHold(number, TRUE);
    }
    else
    {
        /* 捨てたフレームはない */
    }
}

/* 列の先頭の保存が終わった */
static void ExpectFinish(const PendingFrame *pending)
{
    Model *model;
    uint8_t index;
    uint8_t lost;
    uint8_t given;

    if (pending != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    model = Fuzz_EditModel();
    index = pending->judged.index;
    if (pending->fails == FALSE)
    {
        ExpectSaved(pending);
    }
    else
    {
        ExpectDiscard(index, "NVM_WRITE_FAILED");
        if (pending->dropped == TRUE)
        {
            model->counter[index] = pending->judged.counter; /* 動いている間は断る */
        }
        else
        {
            /* 番号は進めない */
        }
    }
    lost = (pending->highest > pending->judged.counter);
    if (lost == TRUE)
    {
        ExpectLost(index);
    }
    else
    {
        /* 渡したか、前の値のままでよい */
    }
    HoldNewer(*pending);
}

/* 先頭の保存が終わっていれば、列から取り出す */
static uint8_t TakeFirst(PendingFrame *first)
{
    Model *model;
    const World *world;
    uint32_t i;
    uint32_t kept;
    uint8_t ready;
    uint8_t given;

    if (first != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    *first = model->queue[0];
    if (first->waited >= first->delay)
    {
        ready = TRUE;
    }
    else
    {
        ready = FALSE;
    }
    if ((ready == TRUE) && (Bsw_Messages[first->judged.index].role == BSW_ROLE_KEY_UPDATE) &&
        (model->hasWaited == TRUE) && (model->waitedTick == world->tick))
    {
        ready = FALSE;
        Fuzz_Saw("UPDATE_WAITED_FOR_SPEED");
    }
    else
    {
        /* 順番をゆずらない */
    }
    if (ready == TRUE)
    {
        /* 先頭を除き、残りを前に詰める */
        kept = 0U;
        for (i = 1U; i < model->queueCount; i++)
        {
            model->queue[kept] = model->queue[i];
            kept++;
        }
        model->queueCount = kept;
    }
    else
    {
        /* まだ取り出さない */
    }
    return ready;
}

/* 待ってから SWC へ渡す順番が来た周期を覚える */
static void NoteWaited(uint8_t waited)
{
    Model *model;
    const World *world;

    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    if (waited == TRUE)
    {
        model->hasWaited = TRUE;
        model->waitedTick = world->tick;
    }
    else
    {
        /* 届いた周期のうちに片付いた */
    }
}

void Fuzz_ExpectDrain(void)
{
    static PendingFrame first;
    Model *model;
    const World *world;
    uint32_t i;
    uint8_t ready;
    uint8_t waited;

    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    ready = TRUE;
    ExpectLate();
    for (i = 0U; i < MAX_DRAIN; i++)
    {
        if ((ready == TRUE) && (model->queueCount > 0U))
        {
            ready = TRUE;
        }
        else
        {
            ready = FALSE;
        }
        if (ready == TRUE)
        {
            ready = TakeFirst(&first);
        }
        else
        {
            /* 残りの回は、何もしない */
        }
        if (ready == TRUE)
        {
            ExpectFinish(&first);
            waited = GoesToSwc(first.judged.index);
            if ((waited == TRUE) && (first.tick != world->tick))
            {
                waited = TRUE;
            }
            else
            {
                waited = FALSE;
            }
            NoteWaited(waited);
        }
        else
        {
            /* 同じく */
        }
    }
}

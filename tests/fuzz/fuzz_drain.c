/* 模型：番号の保存を待つ列から、フレームを取り出して片付ける（SWR-024） */

#include "fuzz_model.h"

#define TEXT_KEY_REPLACED ("KEY_REPLACED")
#define TEXT_SPEED_LOST ("SPEED_LOST")
#define TEXT_DELIVERED_AFTER_WAIT ("DELIVERED_AFTER_WAIT")
#define TEXT_DROPPED_COUNTER_SAVED ("DROPPED_COUNTER_SAVED")
#define TEXT_UPDATE_WAITED_FOR_SPEED ("UPDATE_WAITED_FOR_SPEED")
#define TEXT_NVM_LATE ("NVM_LATE")
#define TEXT_NVM_WRITE_FAILED ("NVM_WRITE_FAILED")

static uint8_t GoesToSwc(uint8_t index);
static void ExpectDiscard(uint8_t index, const char *reason);
static void ExpectLost(uint8_t index);
static void SawWait(uint32_t waited);
static void ExpectDrop(PendingFrame *pending, const char *reason);
static void ExpectLate(void);
static void ExpectSaved(const PendingFrame *pending);
static void HoldNewer(PendingFrame pending);
static void ExpectFinish(const PendingFrame *pending);
static uint8_t TakeFirst(PendingFrame *first);
static void NoteWaited(PendingFrame pending);
static void RefuseDropped(PendingFrame pending);
static void RemoveFirst(void);
static uint8_t DrainFirst(void);

static const Judgement NoJudgement = {.index = 0U};
static const PendingFrame NoPending = {.highest = 0U};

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

static void ExpectDiscard(uint8_t index, const char *reason)
{
    Model *model;
    uint8_t command;

    if (reason != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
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
            Fuzz_Saw(TEXT_SPEED_LOST);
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
    if (waited > NONE)
    {
        Fuzz_Saw(TEXT_DELIVERED_AFTER_WAIT);
    }
    else
    {
        /* 届いた周期のうちに渡す */
    }
}

/* 待っているフレームを、その場で捨てる。番号の保存は続ける */
static void ExpectDrop(PendingFrame *pending, const char *reason)
{

    if ((pending != NULL) && (reason != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    pending->dropped = TRUE;
    ExpectDiscard(pending->judged.index, reason);
}

/* 鍵が替わった周期に、その鍵で守ったフレームを捨てる（SWR-033） */
void Fuzz_ExpectReplaced(uint8_t keyId)
{
    PendingFrame *pending;
    uint8_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        pending = Fuzz_EditPending(i);
        if ((pending != NULL) && (Bsw_Messages[i].keyId == keyId) && (pending->dropped == FALSE))
        {
            ExpectDrop(pending, TEXT_KEY_REPLACED);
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
    uint32_t waited;

    world = Fuzz_GetWorld();
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        pending = Fuzz_EditPending(i);
        waited = 0U;
        if (pending != NULL)
        {
            waited = world->tick - pending->tick;
        }
        else
        {
            /* 待っていない */
        }
        if ((waited >= HOLD_CYCLES) && (pending->dropped == FALSE))
        {
            ExpectDrop(pending, TEXT_NVM_LATE);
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

    if (pending != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    index = pending->judged.index;
    waited = world->tick - pending->tick;
    model->counter[index] = pending->judged.counter;
    if (pending->dropped == TRUE)
    {
        Fuzz_Saw(TEXT_DROPPED_COUNTER_SAVED);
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

    number = NoJudgement;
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
    number = NoJudgement;
}

/* 保存に失敗した、捨てたフレームの番号。動いている間は断る */
static void RefuseDropped(PendingFrame pending)
{
    Model *model;

    model = Fuzz_EditModel();
    if (pending.dropped == TRUE)
    {
        model->counter[pending.judged.index] = pending.judged.counter;
    }
    else
    {
        /* 番号は進めない */
    }
}

/* 列の先頭の保存が終わった */
static void ExpectFinish(const PendingFrame *pending)
{
    if (pending != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    if (pending->fails == FALSE)
    {
        ExpectSaved(pending);
    }
    else
    {
        ExpectDiscard(pending->judged.index, TEXT_NVM_WRITE_FAILED);
        RefuseDropped(*pending);
    }
    if (pending->highest > pending->judged.counter)
    {
        ExpectLost(pending->judged.index);
    }
    else
    {
        /* 渡したか、前の値のままでよい */
    }
    HoldNewer(*pending);
}

/* 先頭を除き、残りを前に詰める */
static void RemoveFirst(void)
{
    Model *model;
    uint32_t i;
    uint32_t kept;

    model = Fuzz_EditModel();
    kept = 0U;
    for (i = 1U; i < model->queueCount; i++)
    {
        model->queue[kept] = model->queue[i];
        kept = i;
    }
    model->queueCount = kept;
}

/* 先頭の保存が終わっていれば、列から取り出す */
static uint8_t TakeFirst(PendingFrame *first)
{
    const Model *model;
    const World *world;
    uint8_t ready;

    if (first != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    model = Fuzz_GetModel();
    world = Fuzz_GetWorld();
    *first = model->queue[0];
    ready = FALSE;
    if (first->waited < first->delay)
    {
        /* まだ取り出さない */
    }
    else if ((Bsw_Messages[first->judged.index].role == BSW_ROLE_KEY_UPDATE) && (model->hasWaited == TRUE) &&
             (model->waitedTick == world->tick))
    {
        Fuzz_Saw(TEXT_UPDATE_WAITED_FOR_SPEED); /* 順番をゆずる */
    }
    else
    {
        ready = TRUE;
        RemoveFirst();
    }
    return ready;
}

/* 待ってから SWC へ渡す順番が来た周期を覚える */
static void NoteWaited(PendingFrame pending)
{
    Model *model;
    const World *world;
    uint8_t forSwc;

    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    forSwc = GoesToSwc(pending.judged.index);
    if ((forSwc == TRUE) && (pending.tick != world->tick))
    {
        model->hasWaited = TRUE;
        model->waitedTick = world->tick;
    }
    else
    {
        /* SWC は使わないか、届いた周期のうちに片付いた */
    }
}

/* 先頭のフレームを片付けたら TRUE。待つフレームがないか、まだ渡せなければ FALSE */
static uint8_t DrainFirst(void)
{
    static PendingFrame first;
    const Model *model;
    uint8_t ready;

    model = Fuzz_GetModel();
    ready = FALSE;
    if (model->queueCount > NONE)
    {
        ready = TakeFirst(&first);
    }
    else
    {
        /* 待つフレームはない */
    }
    if (ready == TRUE)
    {
        ExpectFinish(&first);
        NoteWaited(first);
    }
    else
    {
        /* 先頭の順番が来ていない */
    }
    first = NoPending;
    return ready;
}

void Fuzz_ExpectDrain(void)
{
    uint32_t limit;
    uint32_t i;
    uint8_t more;

    ExpectLate();
    more = TRUE;
    /* 1つの番号につき、フレームと、捨てたフレームの番号の、2つまで */
    limit = BSW_MAX_MESSAGES + BSW_MAX_MESSAGES;
    for (i = 0U; i < limit; i++)
    {
        if (more == TRUE)
        {
            more = DrainFirst();
        }
        else
        {
            /* 残りの回は、何もしない */
        }
    }
}

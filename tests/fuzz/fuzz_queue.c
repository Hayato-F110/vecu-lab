/* 模型：認証に通ったフレームが、番号の保存を待つ列（SWR-024） */

#include "fuzz_model.h"

#define TEXT_NVM_BUSY ("NVM_BUSY")

static PendingFrame *AddPending(void);
static uint8_t WillFail(uint8_t index);

static const PendingFrame NoPending = {.highest = 0U};

PendingFrame *Fuzz_EditPending(uint8_t index)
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

    pending = Fuzz_EditPending(judged.index);
    if (pending != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    pending->highest = judged.counter;
    if (pending->busyReported == FALSE)
    {
        pending->busyReported = TRUE;
        Fuzz_ExpectEvent(TEXT_NVM_BUSY, Bsw_Messages[judged.index].name);
    }
    else
    {
        /* 1つの保存につき、1回だけ記録する */
    }
}

const PendingFrame *Fuzz_FindPending(uint8_t index)
{
    const PendingFrame *found;

    found = Fuzz_EditPending(index);
    return found;
}

uint64_t Fuzz_LastCounter(uint8_t index)
{
    const Model *model;
    const PendingFrame *pending;
    uint64_t result;

    model = Fuzz_GetModel();
    pending = Fuzz_EditPending(index);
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

/* 列の最後に、空の場所を作る */
static PendingFrame *AddPending(void)
{
    Model *model;
    PendingFrame *pending;

    model = Fuzz_EditModel();
    if (model->queueCount < BSW_MAX_MESSAGES)
    {
        /* 場所がある */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    pending = &model->queue[model->queueCount];
    model->queueCount = Fuzz_Next(model->queueCount);
    *pending = NoPending;
    pending->motion = model->motion;
    return pending;
}

/* この番号の保存を、失敗させるか */
static uint8_t WillFail(uint8_t index)
{
    const World *world;
    uint8_t fails;

    world = Fuzz_GetWorld();
    if ((world->saveFails[index] == TRUE) || (world->fail.counter == TRUE))
    {
        fails = TRUE;
    }
    else
    {
        fails = FALSE;
    }
    return fails;
}

/* 番号の保存を頼み、列の最後に並べる */
void Fuzz_ExpectHold(Judgement judged, uint8_t dropped)
{
    const World *world;
    PendingFrame *pending;
    Item *item;

    world = Fuzz_GetWorld();
    pending = AddPending();
    pending->judged = judged;
    pending->highest = judged.counter;
    pending->tick = world->tick;
    pending->delay = world->saveDelay[judged.index];
    pending->fails = WillFail(judged.index);
    pending->dropped = dropped;
    item = Fuzz_AddExpected(ITEM_COUNTER);
    item->id = Bsw_Messages[judged.index].dataId;
    item->value = judged.counter;
    if (Bsw_Messages[judged.index].role == BSW_ROLE_KEY_UPDATE) /* SWR-013 */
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

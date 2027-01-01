/* F-8 の見張り：届いた車速・要求の事実から、停車中だったかを決める。模型の列は使わない */
#include "fuzz_check.h"
#include "fuzz_swc.h"

#define MAX_FACTS (49U)

typedef struct
{
    uint64_t counter;
    uint32_t order; /* 届いた順 */
    uint32_t tick;
    uint8_t value;
    uint8_t failed; /* 自分の番号の保存に失敗した */
} JudgedFact;

typedef struct
{
    JudgedFact items[MAX_FACTS];
    uint32_t count;
} FactList;

static void AddFact(FactList *list, const Judgement *judged, uint8_t failed);
static void SortFact(const Judgement *judged);
static uint32_t OrderOf(const FactList *list, uint64_t counter);
static uint8_t IsStopped(JudgedFact latest, uint32_t now);
static uint8_t Weigh(JudgedFact speed, uint8_t counted, uint8_t before, uint32_t now);
static uint8_t WasStopped(uint32_t order, uint8_t isUpdate);
static uint8_t HasFailed(uint8_t index, uint64_t counter);
static uint8_t IsCounted(JudgedFact speed, uint32_t order, uint8_t isUpdate);

static FactList Speeds;
static FactList Unlocks;
static FactList Updates;
static uint32_t ArrivalOrder;

void Fuzz_ResetFacts(void)
{
    ArrivalOrder = 0U;
}

void Fuzz_ClearFacts(void)
{
    Speeds.count = 0U;
    Unlocks.count = 0U;
    Updates.count = 0U;
}

static void AddFact(FactList *list, const Judgement *judged, uint8_t failed)
{
    const World *world;
    JudgedFact *fact;

    if ((list != NULL) && (judged != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    world = Fuzz_GetWorld();
    if (list->count < MAX_FACTS)
    {
        fact = &list->items[list->count];
        fact->counter = judged->counter;
        fact->order = ArrivalOrder;
        fact->tick = world->tick;
        fact->value = judged->payload[0];
        fact->failed = failed;
        list->count++;
    }
    else
    {
        Fuzz_Require(FALSE); /* 1つの入力では、ここまで届かない */
    }
}

/* 自分の番号の保存に失敗した車速か */
static uint8_t HasFailed(uint8_t index, uint64_t counter)
{
    const World *world;
    Save save;
    uint8_t failed;

    world = Fuzz_GetWorld();
    save = world->saves[index];
    if ((save.own == TRUE) && (save.value == counter) && (save.status == NVM_FAILED))
    {
        failed = TRUE;
    }
    else
    {
        failed = FALSE;
    }
    return failed;
}

/* 車速・解錠の要求・鍵の更新に分けて覚える */
static void SortFact(const Judgement *judged)
{
    const FuzzSetup *setup;
    uint8_t failed;
    uint8_t isSpeed;

    if (judged != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    isSpeed = Fuzz_IsSpeed(judged->index);
    if (isSpeed == TRUE)
    {
        failed = HasFailed(judged->index, judged->counter);
        AddFact(&Speeds, judged, failed);
    }
    else if (Bsw_Messages[judged->index].role == BSW_ROLE_COMMAND)
    {
        AddFact(&Unlocks, judged, FALSE);
    }
    else if (judged->index == setup->updateIndex)
    {
        AddFact(&Updates, judged, FALSE);
    }
    else
    {
        /* F-8 には使わない */
    }
}

void Fuzz_RecordArrival(const Judgement *judged)
{

    if (judged != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    if (judged->verdict == ACCEPT)
    {
        ArrivalOrder = Fuzz_Next(ArrivalOrder);
        SortFact(judged);
    }
    else
    {
        /* 断ったフレームは、事実にしない */
    }
}

void Fuzz_AssumeStopped(void)
{
    static const Judgement speed = {.verdict = ACCEPT};

    AddFact(&Speeds, &speed, FALSE);
    ArrivalOrder = Fuzz_Next(ArrivalOrder);
}

void Fuzz_FailSpeed(uint64_t counter)
{
    uint32_t i;

    for (i = 0U; i < Speeds.count; i++)
    {
        if (Speeds.items[i].counter == counter)
        {
            Speeds.items[i].failed = TRUE;
        }
        else
        {
            /* 別の車速 */
        }
    }
}

/* 番号が counter の要求が届いた順。なければ、最後に届いたことにする */
static uint32_t OrderOf(const FactList *list, uint64_t counter)
{
    uint32_t i;
    uint32_t order;

    if (list != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    order = ArrivalOrder;
    for (i = 0U; i < list->count; i++)
    {
        if (list->items[i].counter == counter)
        {
            order = list->items[i].order;
        }
        else
        {
            /* 別の要求 */
        }
    }
    return order;
}

/* 使う車速が、now の周期に、停車中で、まだ信じてよい時間の中か */
static uint8_t IsStopped(JudgedFact latest, uint32_t now)
{
    uint32_t age;
    uint32_t trusted; /* 車速を、待つ時間も含めて信じてよい時間 */
    uint8_t result;

    age = now - latest.tick;
    trusted = HOLD_CYCLES + SPEED_CYCLES;
    if ((latest.value < MOVING_SPEED) && (age < trusted))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

/* 車速 speed まで見た時点の答え。before は、1つ前までの答え */
static uint8_t Weigh(JudgedFact speed, uint8_t counted, uint8_t before, uint32_t now)
{
    uint8_t result;

    result = before;
    if ((counted == TRUE) && (speed.failed == FALSE)) /* 保存に失敗した車速では、値を変えない（SWR-042） */
    {
        result = IsStopped(speed, now);
    }
    else
    {
        /* 使えない車速 */
    }
    return result;
}

/* order 番目に届いたものを使うときに、もう使える車速か */
static uint8_t IsCounted(JudgedFact speed, uint32_t order, uint8_t isUpdate)
{
    const World *world;
    uint8_t counted;

    world = Fuzz_GetWorld();
    if ((isUpdate == TRUE) && (speed.order < order) && (speed.tick != world->tick))
    {
        counted = TRUE; /* 車の状態は、次の周期に変わる */
    }
    else if ((isUpdate == FALSE) && ((speed.order < order) || (speed.counter <= world->lastSpeed)))
    {
        counted = TRUE; /* SWC が読み終えた車速も使う */
    }
    else
    {
        counted = FALSE;
    }
    return counted;
}

/* order 番目に届いた解錠の要求か、鍵の更新を使うときに、停車中だったか */
static uint8_t WasStopped(uint32_t order, uint8_t isUpdate)
{
    const World *world;
    uint32_t now;
    uint32_t i;
    uint8_t counted;
    uint8_t result;

    world = Fuzz_GetWorld();
    if (isUpdate == TRUE)
    {
        /* 鍵の更新が見るのは、SWC が前の周期に知らせた車の状態。ECU
         * が止まると、その間は古いまま（残るリスク） */
        now = world->motionTick + 1U;
    }
    else
    {
        now = world->tick;
    }
    result = FALSE; /* 車速がなければ、停車中とは言えない */
    for (i = 0U; i < Speeds.count; i++)
    {
        counted = IsCounted(Speeds.items[i], order, isUpdate);
        result = Weigh(Speeds.items[i], counted, result, now);
    }
    return result;
}

uint8_t Fuzz_UpdateWasStopped(uint64_t counter)
{
    uint32_t order;
    uint8_t result;

    order = OrderOf(&Updates, counter);
    result = WasStopped(order, TRUE);
    return result;
}

uint8_t Fuzz_UnlockWasStopped(uint64_t counter)
{
    uint32_t order;
    uint8_t result;

    order = OrderOf(&Unlocks, counter);
    result = WasStopped(order, FALSE);
    return result;
}

/* F-8 の見張り：届いた車速・要求の事実から、停車中だったかを決める。模型の列は使わない */
#include "fuzz_check.h"
#include "fuzz_swc.h"

#define MAX_FACTS (MAX_OPS + 1U)
#define TRUSTED_CYCLES (HOLD_CYCLES + SPEED_CYCLES) /* 車速を、待つ時間も含めて信じてよい時間 */

typedef struct
{
    uint64_t counter;
    uint32_t order; /* 届いた順 */
    uint32_t tick;
    uint8_t value;
    bool failed; /* 自分の番号の保存に失敗した */
} JudgedFact;

typedef struct
{
    JudgedFact items[MAX_FACTS];
    uint32_t count;
} FactList;

static FactList Speeds;
static FactList Unlocks;
static FactList Updates;
static uint32_t ArrivalOrder;

static void AddFact(FactList *list, const Judgement *judged, bool failed);
static void SortFact(const Judgement *judged);
static uint32_t OrderOf(const FactList *list, uint64_t counter);
static bool IsStopped(JudgedFact latest);
static bool Weigh(JudgedFact speed, bool counted, bool before);
static bool WasStopped(uint32_t order, bool isUpdate);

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

static void AddFact(FactList *list, const Judgement *judged, bool failed)
{
    const World *world;
    JudgedFact *fact;
    bool given;

    given = (list != NULL) && (judged != NULL);
    Fuzz_Require(given);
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
        /* 1つの入力では、ここまで届かない */
    }
}

/* 車速・解錠の要求・鍵の更新に分けて覚える */
static void SortFact(const Judgement *judged)
{
    const FuzzSetup *setup;
    const World *world;
    Save save;
    bool failed;
    bool isSpeed;
    bool given;

    given = (judged != NULL);
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    world = Fuzz_GetWorld();
    save = world->saves[judged->index];
    failed = save.own && (save.value == judged->counter) && (save.status == NVM_FAILED);
    isSpeed = Fuzz_IsSpeed(judged->index);
    if (isSpeed == true)
    {
        AddFact(&Speeds, judged, failed);
    }
    else if (Bsw_Messages[judged->index].role == BSW_ROLE_COMMAND)
    {
        AddFact(&Unlocks, judged, false);
    }
    else if (judged->index == setup->updateIndex)
    {
        AddFact(&Updates, judged, false);
    }
    else
    {
        /* F-8 には使わない */
    }
}

void Fuzz_RecordArrival(const Judgement *judged)
{
    bool given;

    given = (judged != NULL);
    Fuzz_Require(given);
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

    AddFact(&Speeds, &speed, false);
    ArrivalOrder = Fuzz_Next(ArrivalOrder);
}

void Fuzz_FailSpeed(uint64_t counter)
{
    uint32_t i;

    for (i = 0U; i < Speeds.count; i++)
    {
        if (Speeds.items[i].counter == counter)
        {
            Speeds.items[i].failed = true;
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
    bool given;

    given = (list != NULL);
    Fuzz_Require(given);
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

/* 使う車速が、停車中で、まだ信じてよい時間の中か */
static bool IsStopped(JudgedFact latest)
{
    const World *world;
    bool result;

    world = Fuzz_GetWorld();
    result = (latest.value < MOVING_SPEED) && ((world->tick - latest.tick) < TRUSTED_CYCLES);
    return result;
}

/* 車速 speed まで見た時点の答え。before は、1つ前までの答え */
static bool Weigh(JudgedFact speed, bool counted, bool before)
{
    bool result;
    bool used;

    result = before;
    used = counted && (speed.failed == false); /* 保存に失敗した車速では、値を変えない（SWR-042） */
    if (used == true)
    {
        result = IsStopped(speed);
    }
    else
    {
        /* 使えない車速 */
    }
    return result;
}

/* order 番目に届いた解錠の要求か、鍵の更新を使うときに、停車中だったか */
static bool WasStopped(uint32_t order, bool isUpdate)
{
    const World *world;
    JudgedFact speed;
    uint32_t i;
    bool counted;
    bool result;

    world = Fuzz_GetWorld();
    result = false; /* 車速がなければ、停車中とは言えない */
    for (i = 0U; i < Speeds.count; i++)
    {
        speed = Speeds.items[i];
        counted = (speed.order < order);
        if (isUpdate == true)
        {
            counted = counted && (speed.tick != world->tick); /* 車の状態は、次の周期に変わる */
        }
        else
        {
            counted = counted || (speed.counter <= world->lastSpeed); /* SWC が読み終えた車速も使う */
        }
        result = Weigh(speed, counted, result);
    }
    return result;
}

bool Fuzz_UpdateWasStopped(uint64_t counter)
{
    uint32_t order;
    bool result;

    order = OrderOf(&Updates, counter);
    result = WasStopped(order, true);
    return result;
}

bool Fuzz_UnlockWasStopped(uint64_t counter)
{
    uint32_t order;
    bool result;

    order = OrderOf(&Unlocks, counter);
    result = WasStopped(order, false);
    return result;
}

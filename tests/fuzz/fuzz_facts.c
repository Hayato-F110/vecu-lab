/* F-8 の見張り：届いた車速・要求の事実から、停車中だったかを決める。模型の列は使わない */
#include "fuzz_check.h"
#include "fuzz_swc.h"

#define MAX_FACTS (49U)
#define TRUSTED_CYCLES (70U) /* 車速を、待つ時間も含めて信じてよい時間 */

_Static_assert(MAX_FACTS == (MAX_OPS + 1U), "MAX_FACTS の値");
_Static_assert(TRUSTED_CYCLES == (HOLD_CYCLES + SPEED_CYCLES), "TRUSTED_CYCLES の値");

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
static uint8_t IsStopped(JudgedFact latest);
static uint8_t Weigh(JudgedFact speed, uint8_t counted, uint8_t before);
static uint8_t WasStopped(uint32_t order, uint8_t isUpdate);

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
    uint8_t given;

    if ((list != NULL) && (judged != NULL))
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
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
    uint8_t failed;
    uint8_t isSpeed;
    uint8_t given;

    if (judged != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    world = Fuzz_GetWorld();
    save = world->saves[judged->index];
    if ((save.own == TRUE) && (save.value == judged->counter) && (save.status == NVM_FAILED))
    {
        failed = TRUE;
    }
    else
    {
        failed = FALSE;
    }
    isSpeed = Fuzz_IsSpeed(judged->index);
    if (isSpeed == TRUE)
    {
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
    uint8_t given;

    if (judged != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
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
    uint8_t given;

    if (list != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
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
static uint8_t IsStopped(JudgedFact latest)
{
    const World *world;
    uint8_t result;

    world = Fuzz_GetWorld();
    result = (latest.value < MOVING_SPEED) && ((world->tick - latest.tick) < TRUSTED_CYCLES);
    return result;
}

/* 車速 speed まで見た時点の答え。before は、1つ前までの答え */
static uint8_t Weigh(JudgedFact speed, uint8_t counted, uint8_t before)
{
    uint8_t result;

    result = before;
    if ((counted == TRUE) && (speed.failed == FALSE)) /* 保存に失敗した車速では、値を変えない（SWR-042） */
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
static uint8_t WasStopped(uint32_t order, uint8_t isUpdate)
{
    const World *world;
    JudgedFact speed;
    uint32_t i;
    uint8_t counted;
    uint8_t result;

    world = Fuzz_GetWorld();
    result = FALSE; /* 車速がなければ、停車中とは言えない */
    for (i = 0U; i < Speeds.count; i++)
    {
        speed = Speeds.items[i];
        if (speed.order < order)
        {
            counted = TRUE;
        }
        else
        {
            counted = FALSE;
        }
        if (isUpdate == TRUE)
        {
            if ((counted == TRUE) && (speed.tick != world->tick)) /* 車の状態は、次の周期に変わる */
            {
                counted = TRUE;
            }
            else
            {
                counted = FALSE;
            }
        }
        else
        {
            if ((counted == TRUE) || (speed.counter <= world->lastSpeed)) /* SWC が読み終えた車速も使う */
            {
                counted = TRUE;
            }
            else
            {
                counted = FALSE;
            }
        }
        result = Weigh(speed, counted, result);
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

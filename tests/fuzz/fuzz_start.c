/* 起動（EcuM_Run と同じ順番）と、入力1つの始めの状態 */
#include <string.h>

#include "BswM.h"
#include "CanIf.h"
#include "Csm.h"
#include "KeyM.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "fuzz_check.h"
#include "fuzz_swc.h"

#define EDGE_COUNT (5U)
/* 始めの保存の遅さを、メッセージごとに散らすための掛け算 */
#define SLOW_MASK (127U)
#define SLOW_STEP (29U)
#define SLOW_SPREAD (83U)
#define CLOCK_MASK (31U)
#define MOTION_MASK (3U)
#define RULE_F7 ("F-7")
#define TEXT_NOT_STARTED ("起動しない")
#define FIRST_COUNTER (0U)
#define DELAYS (31U)
#define ONLY_ONE (0U)            /* この種類の鍵は、1つだけ */
#define SAVE_AT_ONCE_BELOW (40U) /* 保存の速さを選ぶ1バイト。小さいほうから順に見る */
#define SAVE_SOON_BELOW (140U)
#define SAVE_EDGE_BELOW (180U)
#define SAVE_FAILS_FROM (230U)
#define CLOCK_LATE_FROM (192U)
#define EDGE_FROM (200U)
#define STOPPED_BELOW (208U)

/* 入力の始めの4バイト */
typedef struct
{
    uint8_t clock;
    uint8_t edge;
    uint8_t motion;
    uint8_t slow;
} Opening;

static void StartBsw(void);
static void ExpectCounter(uint8_t index);
static void ClearState(void);
static void SlowDown(uint8_t slow);
static void MakeUnlockKey(void);
static void PutEdge(uint8_t edge);
static void StopCar(void);
static uint32_t ChooseClock(uint8_t choice);
static Opening TakeOpening(void);
static uint8_t UsesSwc(uint8_t choice);

/* 本物の起動。起動しなければ F-7 */
static void StartBsw(void)
{
    static uint8_t first;
    static uint8_t second;
    Std_ReturnType csm;
    Std_ReturnType keym;
    Std_ReturnType secpdu;
    Std_ReturnType canif;
    uint8_t started;

    BswM_Init();
    Rte_Start();
    Swc_Reset();
    csm = Csm_Init();
    keym = KeyM_Init(&first, &second);
    secpdu = SecPdu_Init();
    canif = CanIf_Init(INTERFACE);
    if ((csm == E_OK) && (keym == E_OK) && (secpdu == E_OK) && (canif == E_OK))
    {
        started = TRUE;
    }
    else
    {
        started = FALSE;
    }
    if (started == FALSE)
    {
        Fuzz_Violation(RULE_F7, TEXT_NOT_STARTED);
    }
    else
    {
        /* 起動した */
    }
    first = 0U;
    second = 0U;
}

/* 模型：起動のときの、カウンターの読み出しと予約。失敗は起こさない（起動しないので、F-7 で止まる） */
static void ExpectCounter(uint8_t index)
{
    Model *model;
    uint64_t next;
    uint64_t last;

    model = Fuzz_EditModel();
    last = UINT64_MAX - COUNTER_RESERVE; /* これより大きければ、使い切った */
    model->counter[index] = model->stored[index];
    model->reserved[index] = model->stored[index];
    if ((Bsw_Messages[index].isTx == TRUE) && (model->stored[index] <= last))
    {
        next = model->counter[index] + COUNTER_RESERVE;
        model->reserved[index] = next;
        (void)Fuzz_ExpectStore(index, next); /* 失敗を起こさないので、見ない */
    }
    else if (model->exists[index] == FALSE)
    {
        (void)Fuzz_ExpectStore(index, FIRST_COUNTER); /* 同じく */
    }
    else
    {
        /* 受け手の値がある。または、使い切っている */
    }
}

/* 保存した値だけを残して、起動し直す */
void Fuzz_Start(void)
{
    static const Save none = {.status = NVM_FAILED};
    Model *model;
    World *world;
    uint8_t i;

    model = Fuzz_EditModel();
    world = Fuzz_EditWorld();
    model->motion = BSWM_MOTION_UNKNOWN;
    model->hasWaited = FALSE;
    model->queueCount = 0U;
    Fuzz_ClearFacts();
    world->lastUnlock = 0U;
    world->lastSpeed = 0U;
    for (i = 0U; i < BSW_MAX_MESSAGES; i++)
    {
        world->saves[i] = none;
    }
    StartBsw();
    world->tick = world->startTick;
    world->motionTick = world->startTick;
    Fuzz_ForgetExchanges();
    model->open = TRUE;
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        ExpectCounter(i);
    }
    Fuzz_CheckBefore(Fuzz_NoFrame);
    Fuzz_CheckAfter();
}

void Fuzz_ReportMotion(uint8_t motion)
{
    Model *model;

    model = Fuzz_EditModel();
    BswM_SetVehicleMotion(motion);
    model->motion = BSWM_MOTION_UNKNOWN;
    if (motion <= BSWM_MOTION_STOPPED)
    {
        model->motion = motion;
    }
    else
    {
        /* 決まりにない値は「分からない」になるはず */
    }
}

/* 1つのメッセージの、次からの保存の速さと失敗を決める。メッセージごとに違うので、終わる順番が入れかわる */
void Fuzz_ChooseSave(uint8_t index, uint8_t choice)
{
    World *world;
    uint32_t delay;

    world = Fuzz_EditWorld();
    if (choice < SAVE_AT_ONCE_BELOW)
    {
        delay = 0U;
    }
    else if (choice < SAVE_SOON_BELOW)
    {
        delay = 1U + (choice & 3U);
    }
    else if (choice < SAVE_EDGE_BELOW)
    {
        delay = (HOLD_CYCLES - 2U) + (choice & 3U); /* 期限の境目（18〜21） */
    }
    else
    {
        delay = Fuzz_Pick(choice, DELAYS);
    }
    world->saveDelay[index] = delay;
    if (choice >= SAVE_FAILS_FROM)
    {
        world->saveFails[index] = TRUE;
    }
    else
    {
        world->saveFails[index] = FALSE;
    }
}

/* 前の入力の影響を残さない */
static void ClearState(void)
{
    Model *model;
    World *world;
    Flow *flow;
    size_t length;

    model = Fuzz_EditModel();
    world = Fuzz_EditWorld();
    flow = Fuzz_EditFlow();
    length = sizeof(*model);
    explicit_bzero(model, length);
    length = sizeof(*world);
    explicit_bzero(world, length);
    flow->hasFirst = FALSE;
    flow->hasNext = FALSE;
    flow->opsUsed = 0U;
    Fuzz_ClearItems();
    Fuzz_ForgetNonces();
    Fuzz_ForgetStash();
    Fuzz_ResetFacts();
    Fuzz_StartDigest();
}

/* 半分の入力は、始めから保存が遅い。メッセージごとに散らす */
static void SlowDown(uint8_t slow)
{
    uint8_t i;
    uint32_t choice;

    if (slow > SLOW_MASK)
    {
        for (i = 0U; i < Bsw_Ecu.messageCount; i++)
        {
            choice = ((slow & SLOW_MASK) * SLOW_STEP) + (i * SLOW_SPREAD);
            Fuzz_ChooseSave(i, (uint8_t)choice);
        }
    }
    else
    {
        /* 保存は、その場で終わる */
    }
}

static void MakeUnlockKey(void)
{
    Model *model;
    World *world;
    uint64_t seed;

    model = Fuzz_EditModel();
    world = Fuzz_EditWorld();
    seed = Fuzz_Seed(KIND_UNLOCK_KEY, ONLY_ONE);
    Fuzz_Derive(world->unlockKey, CSM_KEY_LENGTH, seed);
    (void)memcpy(model->unlockKey, world->unlockKey, CSM_KEY_LENGTH);
    (void)memcpy(model->previousKey, world->unlockKey, CSM_KEY_LENGTH);
}

/* 1つのメッセージのカウンターを、使い切る境目に置く */
static void PutEdge(uint8_t edge)
{
    static const uint64_t edges[EDGE_COUNT] = {
        UINT64_MAX - COUNTER_RESERVE - 1U, UINT64_MAX - COUNTER_RESERVE, UINT64_MAX - COUNTER_RESERVE + 1U,
        UINT64_MAX - 1U, UINT64_MAX};
    Model *model;
    World *world;
    uint8_t index;
    uint8_t at;

    model = Fuzz_EditModel();
    world = Fuzz_EditWorld();
    index = Fuzz_Pick(edge, Bsw_Ecu.messageCount);
    at = Fuzz_TakePick(EDGE_COUNT);
    world->stored[index] = edges[at];
    world->hasStored[index] = TRUE;
    model->stored[index] = edges[at];
    model->exists[index] = TRUE;
}

/* 停車中から始める。代役の SWC が動くなら、車速 0 が届いたことにする */
static void StopCar(void)
{
    static const uint8_t speed[BSW_MAX_PAYLOAD] = {0U}; /* 0 km/h */
    const FuzzSetup *setup;
    const World *world;

    setup = Fuzz_GetSetup();
    world = Fuzz_GetWorld();
    Fuzz_ReportMotion(BSWM_MOTION_STOPPED);
    if (world->useSwc == TRUE)
    {
        (void)Real_Rte_OnMessage(setup->speedIndex, speed); /* 0 は範囲の中なので、断られない */
        Fuzz_AssumeStopped();
    }
    else
    {
        /* 車の状態は、入力が決める */
    }
}

/* 時計の始めの値。4つに1つは、値が一周する境目の少し前 */
static uint32_t ChooseClock(uint8_t choice)
{
    uint32_t tick;

    tick = 0U;
    if (choice >= CLOCK_LATE_FROM)
    {
        tick = UINT32_MAX - (choice & CLOCK_MASK);
    }
    else
    {
        /* 0 から */
    }
    return tick;
}

static Opening TakeOpening(void)
{
    Opening with;

    with.clock = Fuzz_TakeByte();
    with.edge = Fuzz_TakeByte();
    with.motion = Fuzz_TakeByte();
    with.slow = Fuzz_TakeByte();
    return with;
}

/* 4つに1つは、SWC を動かさず、車の状態をでたらめに決める */
static uint8_t UsesSwc(uint8_t choice)
{
    const FuzzSetup *setup;
    uint8_t motion;
    uint8_t uses;

    setup = Fuzz_GetSetup();
    motion = choice & MOTION_MASK;
    if ((setup->isSender == FALSE) && (motion != MOTION_MASK))
    {
        uses = TRUE;
    }
    else
    {
        uses = FALSE;
    }
    return uses;
}

void Fuzz_Reset(void)
{
    World *world;
    Opening with;

    world = Fuzz_EditWorld();
    with = TakeOpening();
    ClearState();
    SlowDown(with.slow);
    world->useSwc = UsesSwc(with.motion);
    MakeUnlockKey();
    world->startTick = ChooseClock(with.clock);
    if (with.edge >= EDGE_FROM)
    {
        PutEdge(with.edge);
    }
    else
    {
        /* 工場出荷の状態から */
    }
    Fuzz_Start();
    CanIf_MainFunction(); /* 前の入力で口が止まったままなら、戻す */
    if (with.motion < STOPPED_BELOW)
    {
        StopCar(); /* 多くの入力では、鍵の更新の奥まで進ませる */
    }
    else
    {
        /* 車の状態は「分からない」から */
    }
}

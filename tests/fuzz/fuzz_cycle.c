/* 1周期（10 ms）を進める。本物と模型を、段ごとに照らし合わせる */
#include <errno.h>

#include "CanIf.h"
#include "SecPdu.h"
#include "fuzz_check.h"
#include "fuzz_swc.h"

static void CheckUnlock(SwcResult result);
static void StepSwc(void);
static void ExpectReadError(void);
static void ExpectTimeouts(void);
static void ReceiveInCycle(void);

/* F-8：解錠したのは、停車中だけ */
static void CheckUnlock(SwcResult result)
{
    const World *world;
    bool stopped;

    world = Fuzz_GetWorld();
    stopped = true;
    if (result.unlocked == true)
    {
        Fuzz_Saw("UNLOCKED");
        stopped = Fuzz_UnlockWasStopped(world->lastUnlock);
    }
    else if (result.denied == true)
    {
        Fuzz_Saw("UNLOCK_DENIED");
    }
    else
    {
        /* 要求はない */
    }
    if (stopped == false)
    {
        Fuzz_Violation("F-8", "先に届いた車速が停車中でないのに、解錠した");
    }
    else
    {
        /* 決まりどおり */
    }
}

/* 代役の SWC。車速は RTE から読むので、値の間違いは F-8 で見つける */
static void StepSwc(void)
{
    const World *world;
    Model *model;
    SwcResult result;

    world = Fuzz_GetWorld();
    model = Fuzz_EditModel();
    if (world->useSwc == true)
    {
        result = Swc_Step();
        model->motion = result.motion;
        CheckUnlock(result);
    }
    else
    {
        /* 車の状態は、入力が決める */
    }
}

/* 模型：読み取りの失敗は、続いている間に1回だけ記録する */
static void ExpectReadError(void)
{
    World *world;
    Model *model;
    bool failed;
    bool isNew;

    world = Fuzz_EditWorld();
    model = Fuzz_EditModel();
    failed = (world->readError != 0U) && (world->readError != EINTR);
    isNew = failed && (model->readFailed == false);
    model->readFailed = failed;
    if (isNew == true)
    {
        Fuzz_ExpectEvent("CAN_READ_FAILED", INTERFACE);
    }
    else
    {
        /* 失敗していないか、もう記録した */
    }
    if (failed == true)
    {
        model->open = (world->readError != ENODEV);
    }
    else
    {
        /* 開いたまま */
    }
    world->readError = 0U;
}

/* 模型：待ちきれなかった問いを、時間切れにする */
static void ExpectTimeouts(void)
{
    const FuzzSetup *setup;
    Model *model;
    ExchangeState *exchange;
    uint8_t i;
    uint8_t command;
    bool expired;

    setup = Fuzz_GetSetup();
    model = Fuzz_EditModel();
    for (i = 0U; i < setup->commandCount; i++)
    {
        command = setup->commands[i];
        exchange = &model->exchange[command];
        expired = Fuzz_IsWaiting(command);
        expired = (expired == false) && exchange->waiting && (exchange->arrived == false);
        if (expired == true)
        {
            exchange->waiting = false;
            Fuzz_ExpectEvent("CHALLENGE_TIMEOUT", Bsw_Messages[command].name);
        }
        else
        {
            /* 待っていないか、まだ時間がある */
        }
    }
}

static void ReceiveInCycle(void)
{
    Model *model;
    Flow *flow;

    model = Fuzz_EditModel();
    flow = Fuzz_EditFlow();
    model->open = true; /* 閉じていれば、CanIf が開き直す */
    CanIf_MainFunction();
    Fuzz_FinishFrame();
    flow->hasNext = false;
    ExpectReadError();
    Fuzz_CheckBefore(Fuzz_NoFrame);
    Fuzz_CheckAfter();
}

/* 本物（EcuM.c）と同じ順番：時計 → SecPdu → CanIf → Challenge → SWC */
void Fuzz_RunCycle(void)
{
    World *world;

    world = Fuzz_EditWorld();
    world->tick = world->tick + 1U; /* 一周してよい */
    Fuzz_AdvanceSaves();
    Fuzz_ChooseFailure(world->lateFailure);
    world->lateFailure = 0U;
    SecPdu_MainFunction(); /* 前の周期までに届き、保存を待っていた分 */
    Fuzz_CheckBefore(Fuzz_NoFrame);
    Fuzz_SettleQueue();
    Fuzz_ExpectDrain();
    Fuzz_CheckAfter();

    ReceiveInCycle();

    Challenge_MainFunction();
    Fuzz_CheckBefore(Fuzz_NoFrame);
    ExpectTimeouts();
    Fuzz_CheckAfter();
    StepSwc();
}

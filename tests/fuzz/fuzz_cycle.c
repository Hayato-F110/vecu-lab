/* 1周期（10 ms）を進める。本物と模型を、段ごとに照らし合わせる */
#include <errno.h>

#include "CanIf.h"
#include "SecPdu.h"
#include "fuzz_check.h"
#include "fuzz_swc.h"

#define TEXT_CAN_READ_FAILED ("CAN_READ_FAILED")
#define TEXT_CHALLENGE_TIMEOUT ("CHALLENGE_TIMEOUT")
#define TEXT_UNLOCKED ("UNLOCKED")
#define TEXT_UNLOCK_DENIED ("UNLOCK_DENIED")
#define RULE_F8 ("F-8")
#define TEXT_UNLOCK_SPEED ("先に届いた車速が停車中でないのに、解錠した")

static void CheckUnlock(SwcResult result);
static void StepSwc(void);
static void ExpectReadError(void);
static void ExpectTimeouts(void);
static void ReceiveInCycle(void);

/* F-8：解錠したのは、停車中だけ */
static void CheckUnlock(SwcResult result)
{
    const World *world;
    uint8_t stopped;

    world = Fuzz_GetWorld();
    stopped = TRUE;
    if (result.unlocked == TRUE)
    {
        Fuzz_Saw(TEXT_UNLOCKED);
        stopped = Fuzz_UnlockWasStopped(world->lastUnlock);
    }
    else if (result.denied == TRUE)
    {
        Fuzz_Saw(TEXT_UNLOCK_DENIED);
    }
    else
    {
        /* 要求はない */
    }
    if (stopped == FALSE)
    {
        Fuzz_Violation(RULE_F8, TEXT_UNLOCK_SPEED);
    }
    else
    {
        /* 決まりどおり */
    }
}

/* 代役の SWC。車速は RTE から読むので、値の間違いは F-8 で見つける */
static void StepSwc(void)
{
    World *world;
    Model *model;
    SwcResult result;

    world = Fuzz_EditWorld();
    model = Fuzz_EditModel();
    world->motionTick = world->tick;
    if (world->useSwc == TRUE)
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
    uint8_t failed;

    world = Fuzz_EditWorld();
    model = Fuzz_EditModel();
    if ((world->readError != NONE) && (world->readError != EINTR))
    {
        failed = TRUE;
    }
    else
    {
        failed = FALSE;
    }
    if ((failed == TRUE) && (model->readFailed == FALSE))
    {
        Fuzz_ExpectEvent(TEXT_CAN_READ_FAILED, INTERFACE);
    }
    else
    {
        /* 失敗していないか、もう記録した */
    }
    model->readFailed = failed;
    if (failed == FALSE)
    {
        /* 開いたまま */
    }
    else if (world->readError != ENODEV)
    {
        model->open = TRUE;
    }
    else
    {
        model->open = FALSE;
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
    uint8_t expired;

    setup = Fuzz_GetSetup();
    model = Fuzz_EditModel();
    for (i = 0U; i < setup->commandCount; i++)
    {
        command = setup->commands[i];
        exchange = &model->exchange[command];
        expired = Fuzz_IsWaiting(command);
        if ((expired == FALSE) && (exchange->waiting == TRUE) && (exchange->arrived == FALSE))
        {
            expired = TRUE;
        }
        else
        {
            expired = FALSE;
        }
        if (expired == TRUE)
        {
            exchange->waiting = FALSE;
            Fuzz_ExpectEvent(TEXT_CHALLENGE_TIMEOUT, Bsw_Messages[command].name);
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
    model->open = TRUE; /* 閉じていれば、CanIf が開き直す */
    CanIf_MainFunction();
    Fuzz_FinishFrame();
    flow->hasNext = FALSE;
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

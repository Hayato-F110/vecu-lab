/* 受信フレームの解析のファジングの入口（決まり F-1〜F-8 は docs/test-plans/DTE-15.md）。
 * 入力のバイト列を「操作」の列に読みかえ、本物の CanIf → SecPdu → Challenge・KeyM → Csm → Crypto に入れる。
 * 1操作ごとに、仕様から書いた小さな模型（fuzz_model.h）と照らし合わせ（fuzz_check.h）、違えば番号を出して止まる。
 * CAN は fuzz_can.c、不揮発メモリー・乱数・時計は fuzz_fakes.c の代役。
 * 設定（Bsw_Cfg.c）と RTE は、ECU ごとに生成した本物を使う。
 * 同じ入力は、必ず同じ結果になる（入力の外の値を使わない）。
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "SecPdu.h"
#include "fuzz_check.h"

#define RERUN_MASK (15U) /* 16回に1回、同じ入力を2度流す */
#define ERROR_COUNT (4U)
#define MOTION_COUNT (3U)
#define FEW_CYCLES_MASK (3U)
#define MANY_CYCLES (31U)
#define TEXT_SAVE_SURVIVED_RESTART ("SAVE_SURVIVED_RESTART")
#define TEXT_SAVE_VANISHED_AT_RESTART ("SAVE_VANISHED_AT_RESTART")
#define TEXT_RESTART ("RESTART")
#define ZERO_FILL (0)
#define RULE_R1 ("R-1")
#define TEXT_NOT_REPEATABLE ("同じ入力を2回流したら、結果が違った")
#define SKIP_FROM (240U) /* 選ぶ1バイトが、ここからなら、番号だけを進める（SWR-049） */
#define SKIP_STEP (5U)   /* 進める数は、5 から 80 まで。どの期限（20・50）も、ちょうどと前後を選べる */
#define TEXT_TICKS_SKIPPED ("TICKS_SKIPPED")
#define MANY_FROM (128U)          /* 選ぶ1バイトが、ここからなら、多くの周期を動かす */
#define KNOWN_MOTION_BELOW (224U) /* 1バイトが、これより小さければ、決まりにある車の状態 */

/* libFuzzer が呼ぶ入口 */
int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static void ExpectStart(uint8_t command, const uint8_t *payload);
static void Transmit(void);
static void ExpectStopped(PendingFrame pending, uint8_t written);
static void StopSave(uint8_t index, uint8_t written);
static void StopWhileSaving(uint8_t keep);
static void SkipTicks(uint8_t choice);
static void RunCycles(void);
static void ChangeSave(void);
static void Restart(void);
static void FailRead(void);
static void ChangeMotion(void);
static void PressOrReceive(void);
static void ReceiveFrame(uint8_t op);
static void RunOperation(uint8_t op);
static void RunInput(const uint8_t *data, size_t size);
static void RunAgain(const uint8_t *data, size_t size);

/* 模型：開始の合図を送り、問いを待つ */
static void ExpectStart(uint8_t command, const uint8_t *payload)
{
    static const uint8_t zero[BSW_MAX_PAYLOAD] = {0U};
    const World *world;
    Model *model;
    ExchangeState *exchange;
    Sending start;

    if (payload != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    world = Fuzz_GetWorld();
    model = Fuzz_EditModel();
    exchange = &model->exchange[command];
    start.payload = zero;
    start.challenge = NULL;
    start.index = Bsw_Messages[command].startIndex;
    exchange->waiting = Fuzz_ExpectSend(start);
    exchange->arrived = FALSE; /* 前の操作への問いには答えない */
    exchange->waitingTick = world->tick;
    (void)memcpy(exchange->waitingPayload, payload, BSW_MAX_PAYLOAD);
    Fuzz_SawBothWaiting();
}

/* SWC が送る：キーの操作か、車速 */
static void Transmit(void)
{
    static uint8_t payload[BSW_MAX_PAYLOAD];
    const FuzzSetup *setup;
    uint8_t choice;
    uint8_t command;
    uint8_t isSpeed;

    setup = Fuzz_GetSetup();
    choice = Fuzz_TakeByte();
    command = Fuzz_Pick(choice, setup->commandCount);
    command = setup->commands[command];
    (void)memset(payload, ZERO_FILL, BSW_MAX_PAYLOAD);
    payload[0] = 1U; /* 解錠 */
    isSpeed = Fuzz_IsSpeed(command);
    if (isSpeed == TRUE)
    {
        payload[0] = choice;
    }
    else
    {
        /* 解錠の要求 */
    }
    Fuzz_ChooseFailure(choice);
    (void)SecPdu_Transmit(command, payload); /* 断られたかは、模型との照らし合わせで見る */
    Fuzz_CheckBefore(Fuzz_NoFrame);
    ExpectStart(command, payload);
    Fuzz_CheckAfter();
    explicit_bzero(payload, BSW_MAX_PAYLOAD);
}

/* 模型：途中の保存が、書けていたか、消えたか */
static void ExpectStopped(PendingFrame pending, uint8_t written)
{
    if (written == TRUE)
    {
        Fuzz_SettlePending(pending);
        Fuzz_Saw(TEXT_SAVE_SURVIVED_RESTART);
    }
    else
    {
        Fuzz_Saw(TEXT_SAVE_VANISHED_AT_RESTART);
    }
}

/* 1つのメッセージの保存の途中で、電源が切れた。written なら、値は書けていた */
static void StopSave(uint8_t index, uint8_t written)
{
    World *world;
    const PendingFrame *pending;

    world = Fuzz_EditWorld();
    pending = Fuzz_FindPending(index);
    if ((written == TRUE) && (world->saves[index].status == NVM_BUSY) && (world->saves[index].fails == FALSE))
    {
        world->stored[index] = world->saves[index].value;
        world->hasStored[index] = TRUE;
    }
    else
    {
        /* 前の値が残る */
    }
    if (pending == NULL)
    {
        /* 待っているものはない */
    }
    else if (pending->waited < pending->delay)
    {
        ExpectStopped(*pending, written);
    }
    else
    {
        /* 保存は終わり、順番を待っていた */
    }
}

/* 保存の途中で電源が切れた。keep のビットが立っていれば、値は書けていた */
static void StopWhileSaving(uint8_t keep)
{
    uint32_t bit;
    uint8_t i;
    uint8_t written;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        bit = ((uint32_t)keep >> i) & 1U;
        if (bit != NO_BITS)
        {
            written = TRUE;
        }
        else
        {
            written = FALSE;
        }
        StopSave(i, written);
    }
}

/* ---- 操作の実行 ---- */

/* ECU が止まっていて、番号だけが進む（EcuM.c の SkipMissedCycles）。周期は動かさない */
static void SkipTicks(uint8_t choice)
{
    World *world;
    uint32_t steps;

    world = Fuzz_EditWorld();
    steps = ((uint32_t)choice - SKIP_FROM) + 1U;
    world->tick = world->tick + (steps * SKIP_STEP); /* 一周してよい */
    Fuzz_Saw(TEXT_TICKS_SKIPPED);
}

static void RunCycles(void)
{
    uint32_t i;
    uint32_t cycles;
    uint8_t choice;
    uint8_t abandoned;

    choice = Fuzz_TakeByte();
    cycles = choice & FEW_CYCLES_MASK;
    if (choice >= SKIP_FROM)
    {
        cycles = 0U;
        SkipTicks(choice);
    }
    else if (choice >= MANY_FROM)
    {
        cycles = Fuzz_Pick(choice, MANY_CYCLES);
    }
    else
    {
        /* 0〜3 周期 */
    }
    for (i = 0U; i < cycles; i++)
    {
        abandoned = Fuzz_IsAbandoned();
        if (abandoned == FALSE)
        {
            Fuzz_RunCycle();
        }
        else
        {
            /* 捨てた入力。残りは流さない */
        }
    }
}

static void ChangeSave(void)
{
    World *world;
    uint8_t index;
    uint8_t choice;

    world = Fuzz_EditWorld();
    index = Fuzz_TakePick(Bsw_Ecu.messageCount);
    choice = Fuzz_TakeByte();
    Fuzz_ChooseSave(index, choice);
    world->lateFailure = Fuzz_TakeByte();
}

static void Restart(void)
{
    uint8_t keep;

    keep = Fuzz_TakeByte();
    StopWhileSaving(keep);
    Fuzz_Start();
    Fuzz_Saw(TEXT_RESTART);
}

static void FailRead(void)
{
    static const uint32_t errors[ERROR_COUNT] = {ENODEV, ENETDOWN, EINTR, EIO};
    World *world;
    uint8_t at;

    world = Fuzz_EditWorld();
    at = Fuzz_TakePick(ERROR_COUNT);
    world->readError = errors[at];
    Fuzz_RunCycle();
}

static void ChangeMotion(void)
{
    const World *world;
    uint8_t motion;

    world = Fuzz_GetWorld();
    motion = Fuzz_TakeByte();
    if (motion < KNOWN_MOTION_BELOW)
    {
        motion = Fuzz_Pick(motion, MOTION_COUNT);
    }
    else
    {
        /* 決まりにない値 */
    }
    if (world->useSwc == FALSE)
    {
        Fuzz_ReportMotion(motion);
    }
    else
    {
        /* 車の状態は、代役の SWC が決める */
    }
}

static void ReceiveFrame(uint8_t op)
{
    Flow *flow;

    flow = Fuzz_EditFlow();
    flow->hasFirst = Fuzz_MakeFrame(op);
    Fuzz_RunCycle();
}

/* キーの操作。受け手の ECU では、次のフレームを届ける */
static void PressOrReceive(void)
{
    const FuzzSetup *setup;

    setup = Fuzz_GetSetup();
    if (setup->isSender == TRUE)
    {
        Transmit();
    }
    else
    {
        ReceiveFrame(OP_BUILD_FIRST);
    }
}

static void RunOperation(uint8_t op)
{
    switch (op)
    {
        case OP_STASH:
            Fuzz_StashFrame();
            break;
        case OP_TIME_FIRST:
        case OP_TIME_LAST:
            RunCycles();
            break;
        case OP_SAVE:
            ChangeSave();
            break;
        case OP_RESTART:
            Restart();
            break;
        case OP_READ_ERROR:
            FailRead();
            break;
        case OP_MOTION:
            ChangeMotion();
            break;
        case OP_KEY:
            PressOrReceive();
            break;
        default:
            ReceiveFrame(op);
            break;
    }
}

static void RunInput(const uint8_t *data, size_t size)
{
    uint32_t i;
    uint8_t op;
    uint8_t running;

    if ((data != NULL) || (size == NONE))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    Fuzz_StartInput(data, size);
    Fuzz_Reset();
    for (i = 0U; i < MAX_OPS; i++)
    {
        running = Fuzz_IsRunning();
        if (running == TRUE)
        {
            op = Fuzz_TakePick(OP_COUNT);
            Fuzz_UseOperation();
            RunOperation(op);
        }
        else
        {
            /* 残りの回は、何もしない */
        }
    }
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    int result;

    (void)argc;
    (void)argv;
    result = 0;
    Fuzz_Prepare();
    (void)atexit(&Fuzz_PrintSummary); /* 登録できなければ、fuzz.sh が SUMMARY の行がないことで気づく */
    return result;
}

/* 前の入力の影響が残っていれば、同じ入力でも結果が変わる */
static void RunAgain(const uint8_t *data, size_t size)
{
    uint64_t first;
    uint64_t second;

    if ((data != NULL) || (size == NONE))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    first = Fuzz_GetDigest();
    RunInput(data, size);
    second = Fuzz_GetDigest();
    if (second != first)
    {
        Fuzz_Violation(RULE_R1, TEXT_NOT_REPEATABLE);
    }
    else
    {
        /* 同じ結果 */
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    uint32_t turn;
    int result;
    uint8_t abandoned;

    if ((data != NULL) || (size == NONE))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    RunInput(data, size);
    Fuzz_AddDigest();
    turn = Fuzz_CountInput();
    turn = turn & RERUN_MASK;
    abandoned = Fuzz_IsAbandoned();
    if ((abandoned == FALSE) && (turn == NO_BITS))
    {
        RunAgain(data, size);
    }
    else
    {
        /* 1回だけ */
    }
    result = 0; /* 0 のほかは、libFuzzer が使い道を決めている */
    return result;
}

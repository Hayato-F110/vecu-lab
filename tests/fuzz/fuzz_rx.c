/* 受信フレームの解析のファジングの入口（決まり F-1〜F-8 は docs/test-plans/DTE-15.md）。
 * 入力のバイト列を「操作」の列に読みかえ、本物の CanIf → SecPdu → Challenge・KeyM → Csm → Crypto に入れる。
 * 1操作ごとに、仕様から書いた小さな模型（fuzz_model.c）と照らし合わせ（fuzz_check.c）、違えば番号を出して止まる。
 * CAN・不揮発メモリー・乱数・時計は代役（fuzz_fakes.c）。
 * 設定（Bsw_Cfg.c）と RTE は、ECU ごとに生成した本物を使う。
 * 同じ入力は、必ず同じ結果になる（入力の外の値を使わない）。
 */
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Challenge.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "KeyM.h"
#include "NvM.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "Std_Types.h"
#include "fuzz.h"
#include "fuzz_swc.h"

/* libFuzzer が呼ぶ入口 */
int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

/* ---- 操作の実行 ---- */

/* 代役の SWC。車速は RTE から読むので、値の間違いは F-8 で見つける */
static void StepSwc(void)
{
    if (Fuzz_UseSwc)
    {
        const SwcResult result = Swc_Step();

        Fuzz_Model.motion = result.motion;
        if (result.unlocked)
        {
            Fuzz_Saw("UNLOCKED");
            if (!Fuzz_WasStoppedBefore(&Fuzz_Unlocks, Fuzz_LastUnlock))
            {
                Fuzz_Violation("F-8", "先に届いた車速が停車中でないのに、解錠した");
            }
        }
        if (result.denied)
        {
            Fuzz_Saw("UNLOCK_DENIED");
        }
    }
}

/* 模型：この周期に保存が終わる分を片付ける */
static void SettleQueue(void)
{
    for (uint32_t i = 0U; i < Fuzz_QueueCount; i++)
    {
        if (Fuzz_Queue[i].left > 0U)
        {
            Fuzz_Queue[i].left--;
            if (Fuzz_Queue[i].left == 0U)
            {
                Fuzz_SettlePending(&Fuzz_Queue[i]);
            }
        }
    }
}

/* 模型：読み取りの失敗は、続いている間に1回だけ記録する */
static void ExpectReadError(void)
{
    if ((Fuzz_ReadError != 0) && (Fuzz_ReadError != EINTR))
    {
        if (!Fuzz_Model.readFailed)
        {
            Fuzz_ExpectEvent("CAN_READ_FAILED", INTERFACE);
        }
        Fuzz_Model.readFailed = true;
        Fuzz_Model.open = (Fuzz_ReadError != ENODEV);
    }
    else
    {
        Fuzz_Model.readFailed = false;
    }
    Fuzz_ReadError = 0;
}

/* 模型：待ちきれなかった問いを、時間切れにする */
static void ExpectTimeouts(void)
{
    for (uint8_t i = 0U; i < Fuzz_CommandCount; i++)
    {
        if (Fuzz_Model.exchange[Fuzz_Commands[i]].waiting &&
            (!Fuzz_Model.exchange[Fuzz_Commands[i]].arrived) && !Fuzz_IsWaiting(Fuzz_Commands[i]))
        {
            Fuzz_Model.exchange[Fuzz_Commands[i]].waiting = false;
            Fuzz_ExpectEvent("CHALLENGE_TIMEOUT", Bsw_Messages[Fuzz_Commands[i]].name);
        }
    }
}

/* 本物（EcuM.c）と同じ順番：時計 → SecPdu → CanIf → Challenge → SWC */
static void RunCycle(void)
{
    Fuzz_Tick++;
    Fuzz_AdvanceSaves();
    Fuzz_ChooseFailure(Fuzz_LateFailure);
    Fuzz_LateFailure = 0U;
    SecPdu_MainFunction(); /* 前の周期までに届き、保存を待っていた分 */
    Fuzz_CheckBefore(NULL);
    SettleQueue();
    Fuzz_ExpectDrain();
    Fuzz_CheckAfter();

    Fuzz_Model.open = true; /* 閉じていれば、CanIf が開き直す */
    CanIf_MainFunction();
    Fuzz_FinishFrame();
    Fuzz_HasNext = false;
    ExpectReadError();
    Fuzz_CheckBefore(NULL);
    Fuzz_CheckAfter();

    Challenge_MainFunction();
    Fuzz_CheckBefore(NULL);
    ExpectTimeouts();
    Fuzz_CheckAfter();
    StepSwc();
}

/* SWC が送る：キーの操作か、車速 */
static void Transmit(void)
{
    const uint8_t zero[CHALLENGE_LENGTH] = {0};
    const uint8_t choice = Fuzz_TakeByte();
    const uint8_t command = Fuzz_Commands[choice % Fuzz_CommandCount];
    Exchange *const exchange = &Fuzz_Model.exchange[command];
    uint8_t payload[BSW_MAX_PAYLOAD] = {Fuzz_IsSpeed(command) ? choice : 1U};

    Fuzz_ChooseFailure(choice);
    (void)SecPdu_Transmit(command, payload); /* 断られたかは、模型との照らし合わせで見る */
    Fuzz_CheckBefore(NULL);
    exchange->waiting = Fuzz_ExpectSend(Bsw_Messages[command].startIndex, zero, NULL);
    exchange->arrived = false; /* 前の操作への問いには答えない */
    exchange->waitingTick = Fuzz_Tick;
    (void)memcpy(exchange->waitingPayload, payload, sizeof(payload));
    Fuzz_SawBoth(Fuzz_IsWaiting, "BOTH_WAITING");
    Fuzz_CheckAfter();
}

/* SWC が車の状態を知らせる。決まりにない値は「分からない」になるはず */
static void ReportMotion(uint8_t motion)
{
    BswM_SetVehicleMotion(motion);
    Fuzz_Model.motion = (motion <= BSWM_MOTION_STOPPED) ? motion : BSWM_MOTION_UNKNOWN;
}

/* 保存の途中で電源が切れた。keep のビットが立っていれば、値は書けていた */
static void StopWhileSaving(uint8_t keep)
{
    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        const Pending *const pending = Fuzz_FindPending(i);
        const bool written = ((keep >> i) & 1U) != 0U;

        if ((Fuzz_Saves[i].status == NVM_BUSY) && written && !Fuzz_Saves[i].fails)
        {
            Fuzz_Stored[i] = Fuzz_Saves[i].value;
            Fuzz_HasStored[i] = true;
        }
        if ((pending != NULL) && (pending->left > 0U))
        {
            if (written)
            {
                Fuzz_SettlePending(pending);
            }
            Fuzz_Saw(written ? "SAVE_SURVIVED_RESTART" : "SAVE_VANISHED_AT_RESTART");
        }
    }
}

/* 保存した値だけを残して、起動し直す */
static void Start(void)
{
    uint8_t first;
    uint8_t second;

    /* EcuM_Run と同じ順番 */
    BswM_Init();
    Rte_Start();
    Swc_Reset();
    Fuzz_Model.motion = BSWM_MOTION_UNKNOWN;
    Fuzz_Model.hasWaited = false;
    Fuzz_QueueCount = 0U;
    Fuzz_Speeds.count = Fuzz_Unlocks.count = Fuzz_Updates.count = 0U;
    Fuzz_LastUnlock = Fuzz_LastSpeed = 0U;
    for (uint8_t i = 0U; i < BSW_MAX_MESSAGES; i++)
    {
        Fuzz_Saves[i] = (Save){.status = NVM_FAILED};
    }
    if ((Csm_Init() != E_OK) || (KeyM_Init(&first, &second) != E_OK) || (SecPdu_Init() != E_OK) ||
        (CanIf_Init(INTERFACE) != E_OK))
    {
        Fuzz_Violation("F-7", "起動しない");
    }
    Fuzz_Tick = Fuzz_StartTick;
    for (uint8_t i = 0U; i < Fuzz_CommandCount; i++)
    {
        Fuzz_Model.exchange[Fuzz_Commands[i]].issued = false;
        Fuzz_Model.exchange[Fuzz_Commands[i]].waiting = false;
        Fuzz_Model.exchange[Fuzz_Commands[i]].arrived = false;
    }
    Fuzz_Model.open = true;
    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        Fuzz_Model.counter[i] = Fuzz_Model.stored[i];
        Fuzz_Model.reserved[i] = Fuzz_Model.stored[i];
        if (Bsw_Messages[i].isTx && (Fuzz_Model.stored[i] <= (UINT64_MAX - COUNTER_RESERVE)))
        {
            Fuzz_Model.reserved[i] = Fuzz_Model.counter[i] + COUNTER_RESERVE;
            /* 起動のときは失敗を起こさない（失敗すれば、起動しないので F-7 で止まる） */
            (void)Fuzz_ExpectStore(i, Fuzz_Model.reserved[i]);
        }
        else if (!Fuzz_Model.exists[i])
        {
            (void)Fuzz_ExpectStore(i, 0U); /* 同じく、失敗を起こさない */
        }
        else
        {
            /* 受け手の値がある。または、使い切っている */
        }
    }
    Fuzz_CheckBefore(NULL);
    Fuzz_CheckAfter();
}

/* 1つのメッセージの、次からの保存の速さと失敗を決める。メッセージごとに違うので、終わる順番が入れかわる */
static void ChooseSave(uint8_t index, uint8_t choice)
{
    uint32_t delay = choice % 31U;

    if (choice < 40U)
    {
        delay = 0U;
    }
    else if (choice < 140U)
    {
        delay = 1U + (choice % 4U);
    }
    else if (choice < 180U)
    {
        delay = (HOLD_CYCLES - 2U) + (choice % 4U); /* 期限の境目（18〜21） */
    }
    else
    {
        /* 0〜30 のどれか */
    }
    Fuzz_SaveDelay[index] = delay;
    Fuzz_SaveFails[index] = (choice >= 230U);
}

/* 前の入力の影響を残さない */
static void ClearState(void)
{
    (void)memset(&Fuzz_Model, 0, sizeof(Fuzz_Model));
    (void)memset(Fuzz_Stored, 0, sizeof(Fuzz_Stored));
    (void)memset(Fuzz_HasStored, 0, sizeof(Fuzz_HasStored));
    Fuzz_Actual.count = Fuzz_Expected.count = 0U;
    Fuzz_NonceCount = Fuzz_AcceptedCount = Fuzz_RandomCalls = 0U;
    Fuzz_FailCounter = Fuzz_FailKey = Fuzz_FailRandom = Fuzz_FailTx = false;
    Fuzz_HasFirst = Fuzz_HasNext = Fuzz_InFlight = Fuzz_Abandoned = false;
    Fuzz_ReadError = 0;
    Fuzz_LateFailure = 0U;
    Fuzz_ArrivalOrder = 0U;
    (void)memset(Fuzz_SaveDelay, 0, sizeof(Fuzz_SaveDelay));
    (void)memset(Fuzz_SaveFails, 0, sizeof(Fuzz_SaveFails));
}

static void Reset(void)
{
    static const uint64_t Edges[] = {UINT64_MAX - COUNTER_RESERVE - 1U, UINT64_MAX - COUNTER_RESERVE,
                                     UINT64_MAX - COUNTER_RESERVE + 1U, UINT64_MAX - 1U, UINT64_MAX};
    const uint8_t clock = Fuzz_TakeByte();
    const uint8_t edge = Fuzz_TakeByte();
    const uint8_t motion = Fuzz_TakeByte();
    const uint8_t slow = Fuzz_TakeByte();

    ClearState();
    for (uint8_t i = 0U; (slow >= 128U) && (i < Bsw_Ecu.messageCount); i++)
    {
        /* 半分の入力は、始めから保存が遅い。メッセージごとに散らす */
        ChooseSave(i, (uint8_t)(((slow % 128U) * 29U) + (i * 83U)));
    }
    Fuzz_UseSwc = (!Fuzz_IsSender) && ((motion % 4U) != 3U); /* 4つに1つは、車の状態をでたらめに決める */
    Fuzz_OpsLeft = MAX_OPS;
    Fuzz_InputDigest = DIGEST_START;

    Fuzz_Derive(Fuzz_StoredUnlockKey, CSM_KEY_LENGTH, KIND_UNLOCK_KEY, 0U);
    (void)memcpy(Fuzz_Model.unlockKey, Fuzz_StoredUnlockKey, CSM_KEY_LENGTH);
    (void)memcpy(Fuzz_Model.previousKey, Fuzz_StoredUnlockKey, CSM_KEY_LENGTH);
    Fuzz_StartTick = (clock >= 192U) ? (UINT32_MAX - (clock % 32U)) : 0U; /* 時計の値が一周する境目も試す */
    if (edge >= 200U)
    {
        const uint8_t index = edge % Bsw_Ecu.messageCount;

        Fuzz_Stored[index] = Edges[Fuzz_TakeByte() % (sizeof(Edges) / sizeof(Edges[0]))];
        Fuzz_HasStored[index] = true;
        Fuzz_Model.stored[index] = Fuzz_Stored[index];
        Fuzz_Model.exists[index] = true;
    }
    Start();
    CanIf_MainFunction(); /* 前の入力で口が止まったままなら、戻す */
    if (motion < 208U)
    {
        ReportMotion(BSWM_MOTION_STOPPED); /* 多くの入力では、鍵の更新の奥まで進ませる */
        if (Fuzz_UseSwc)
        {
            const Judgement speed = {.verdict = ACCEPT};

            (void)Real_Rte_OnMessage(Fuzz_SpeedIndex, speed.payload); /* 0 km/h */
            Fuzz_AddFact(&Fuzz_Speeds, &speed, false);
            Fuzz_ArrivalOrder++;
        }
    }
}

static void RunOperation(uint8_t op)
{
    if (op == OP_STASH)
    {
        Fuzz_StashFrame();
    }
    else if ((op == OP_TIME_FIRST) || (op == OP_TIME_LAST))
    {
        const uint8_t choice = Fuzz_TakeByte();
        const uint32_t cycles = (choice < 128U) ? (choice % 4U) : (choice % 31U);

        for (uint32_t i = 0U; (i < cycles) && !Fuzz_Abandoned; i++)
        {
            RunCycle();
        }
    }
    else if (op == OP_SAVE)
    {
        const uint8_t index = Fuzz_TakeByte() % Bsw_Ecu.messageCount;

        ChooseSave(index, Fuzz_TakeByte());
        Fuzz_LateFailure = Fuzz_TakeByte();
    }
    else if (op == OP_RESTART)
    {
        StopWhileSaving(Fuzz_TakeByte());
        Start();
        Fuzz_Saw("RESTART");
    }
    else if (op == OP_READ_ERROR)
    {
        static const int Errors[] = {ENODEV, ENETDOWN, EINTR, EIO};

        Fuzz_ReadError = Errors[Fuzz_TakeByte() % (sizeof(Errors) / sizeof(Errors[0]))];
        RunCycle();
    }
    else if (op == OP_MOTION)
    {
        const uint8_t choice = Fuzz_TakeByte();

        if (!Fuzz_UseSwc)
        {
            ReportMotion((choice < 224U) ? (choice % 3U) : choice);
        }
    }
    else if ((op == OP_KEY) && Fuzz_IsSender)
    {
        Transmit();
    }
    else
    {
        Fuzz_HasFirst = Fuzz_MakeFrame((op == OP_KEY) ? (uint8_t)OP_BUILD_FIRST : op);
        RunCycle();
    }
}

static void RunInput(const uint8_t *data, size_t size)
{
    Fuzz_StartInput(data, size);
    Reset();
    while ((Fuzz_OpsLeft > 0U) && (Fuzz_InputLeft > 0U) && !Fuzz_Abandoned)
    {
        const uint8_t op = Fuzz_TakeByte() % OP_COUNT;

        Fuzz_OpsLeft--;
        RunOperation(op);
    }
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (Bsw_Messages[i].role == BSW_ROLE_COMMAND)
        {
            Fuzz_Commands[Fuzz_CommandCount] = i;
            Fuzz_CommandCount++;
            Fuzz_IsSender = Bsw_Messages[i].isTx;
        }
        if (Bsw_Messages[i].role == BSW_ROLE_KEY_UPDATE)
        {
            Fuzz_UpdateIndex = i;
        }
        if (Fuzz_IsSpeed(i))
        {
            Fuzz_SpeedKeyId = Bsw_Messages[i].keyId;
            Fuzz_SpeedIndex = i;
        }
    }
    Fuzz_UnlockKeyId = Bsw_Messages[Fuzz_UpdateIndex].targetKeyId;
    Fuzz_UpdateKeyId = Bsw_Messages[Fuzz_UpdateIndex].keyId;
    Fuzz_Derive(Fuzz_UpdateKey, CSM_KEY_LENGTH, KIND_UPDATE_KEY, 0U);
    Fuzz_Derive(Fuzz_SpeedKey, CSM_KEY_LENGTH, KIND_SPEED_KEY, 0U);
    Fuzz_Derive(Fuzz_PeerKey, CSM_KEY_LENGTH, KIND_PEER_KEY, 0U);
    Fuzz_OnlyRule = getenv("FUZZ_ONLY");
    Fuzz_Trace = (getenv("FUZZ_TRACE") != NULL);
    (void)atexit(Fuzz_PrintSummary); /* 登録できなければ、fuzz.sh が SUMMARY の行がないことで気づく */
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    RunInput(data, size);
    Fuzz_Digest = Fuzz_Mix(Fuzz_Digest, Fuzz_InputDigest);
    if (((Fuzz_InputCount % RERUN_EVERY) == 0U) && !Fuzz_Abandoned)
    {
        /* 前の入力の影響が残っていれば、同じ入力でも結果が変わる */
        const uint64_t first = Fuzz_InputDigest;

        RunInput(data, size);
        if (Fuzz_InputDigest != first)
        {
            Fuzz_Violation("R-1", "同じ入力を2回流したら、結果が違った");
        }
    }
    Fuzz_InputCount++;
    return 0;
}

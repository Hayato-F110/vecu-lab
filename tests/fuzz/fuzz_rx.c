/* 受信フレームの解析のファジングの入口（決まり F-1〜F-8 は docs/test-plans/DTE-15.md）。
 * 入力のバイト列を「操作」の列に読みかえ、本物の CanIf → SecPdu → Challenge・KeyM → Csm → Crypto に入れる。
 * 1操作ごとに、仕様から書いた小さな模型（fuzz_model.c）と照らし合わせ（fuzz_check.c）、違えば番号を出して止まる。
 * CAN・不揮発メモリー・乱数・時計は代役（fuzz_fakes.c）。
 * 設定（Bsw_Cfg.c）と RTE は、ECU ごとに生成した本物を使う。
 * 同じ入力は、必ず同じ結果になる（入力の外の値を使わない）。
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fuzz.h"

/* libFuzzer が呼ぶ入口 */
int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

/* ---- 入力。足りなければ 0 ---- */
static const uint8_t *Input;
size_t Fuzz_InputLeft;

uint8_t Fuzz_TakeByte(void)
{
    uint8_t value = 0U;

    if (Fuzz_InputLeft > 0U)
    {
        value = *Input;
        Input++;
        Fuzz_InputLeft--;
    }
    return value;
}

static uint64_t TakeNumber(uint32_t bytes)
{
    uint64_t value = 0U;

    for (uint32_t i = 0U; i < bytes; i++)
    {
        value = (value << 8U) | Fuzz_TakeByte();
    }
    return value;
}

/* ---- 操作：フレームを作る ---- */
static struct canfd_frame Stash[SLOTS];
static bool StashValid[SLOTS];
static uint32_t StashCount;

static const uint8_t *ChooseKey(uint8_t index)
{
    const uint8_t choice = Fuzz_TakeByte();
    const uint8_t *key = Fuzz_ModelKey(Bsw_Messages[index].keyId);

    if (choice >= 245U)
    {
        key = Fuzz_PeerKey;
    }
    else if (choice >= 240U)
    {
        key = Fuzz_UpdateKey;
    }
    else if (choice >= 235U)
    {
        key = Fuzz_SpeedKey;
    }
    else if (choice >= 225U)
    {
        key = Fuzz_Model.unlockKey;
    }
    else if (choice >= 200U)
    {
        key = Fuzz_Model.previousKey;
    }
    else
    {
        /* 正しい鍵 */
    }
    return key;
}

static uint64_t ChooseCounter(uint8_t index)
{
    const uint8_t choice = Fuzz_TakeByte();
    const uint64_t last = Fuzz_LastCounter(index);
    uint64_t counter = last + 1U;

    if (choice >= 250U)
    {
        counter = TakeNumber(8U);
    }
    else if (choice >= 245U)
    {
        counter = UINT64_MAX;
    }
    else if (choice >= 235U)
    {
        counter = last + COUNTER_RESERVE;
    }
    else if (choice >= 215U)
    {
        counter = last + 1U + Fuzz_TakeByte();
    }
    else if (choice >= 205U)
    {
        counter = last - 1U;
    }
    else if (choice >= 195U)
    {
        counter = last;
    }
    else
    {
        /* 次の値 */
    }
    return counter;
}

static void ChooseUpdatePayload(uint8_t *payload)
{
    const uint8_t choice = Fuzz_TakeByte();

    payload[0] = Fuzz_UnlockKeyId;
    Fuzz_Derive(&payload[8], CSM_KEY_LENGTH, KIND_NEW_KEY, Fuzz_TakeByte());
    if (choice >= 245U)
    {
        (void)memcpy(&payload[8], Fuzz_Model.previousKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 237U)
    {
        (void)memcpy(&payload[8], Fuzz_UpdateKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 230U)
    {
        (void)memcpy(&payload[8], Fuzz_SpeedKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 215U)
    {
        payload[1U + (Fuzz_TakeByte() % 7U)] = Fuzz_TakeByte();
    }
    else if (choice >= 200U)
    {
        payload[0] = Fuzz_TakeByte();
    }
    else
    {
        /* 決まりどおり */
    }
}

static void ChoosePayload(uint8_t index, uint8_t *payload)
{
    const Bsw_MessageRole role = Bsw_Messages[index].role;

    if (role == BSW_ROLE_KEY_UPDATE)
    {
        ChooseUpdatePayload(payload);
    }
    else if ((role == BSW_ROLE_COMMAND) || (role == BSW_ROLE_START))
    {
        const uint8_t choice = Fuzz_TakeByte();

        payload[0] = (role == BSW_ROLE_COMMAND) ? 1U : 0U;
        if ((choice >= 120U) && (choice < 200U) && Fuzz_IsSpeed(index))
        {
            payload[0] = (uint8_t)(249U + (Fuzz_TakeByte() % 7U)); /* 範囲の境目（249〜255） */
        }
        else if (choice >= 200U)
        {
            payload[choice % 8U] = Fuzz_TakeByte();
        }
        else
        {
            /* 決まりどおり */
        }
    }
    else
    {
        Fuzz_Derive(payload, Bsw_Messages[index].payloadLength, KIND_FILL, Fuzz_TakeByte());
    }
}

/* 問いを使う要求だけ。NULL は、問いを認証の計算に含めない */
static const uint8_t *ChooseChallenge(uint8_t command, uint8_t *space)
{
    const uint8_t choice = Fuzz_TakeByte();
    const uint8_t *challenge = Fuzz_Model.exchange[command].issuedValue;

    (void)memset(space, 0, CHALLENGE_LENGTH);
    if (choice >= 245U)
    {
        Fuzz_Derive(space, CHALLENGE_LENGTH, KIND_FILL, Fuzz_TakeByte());
        challenge = space;
    }
    else if (choice >= 235U)
    {
        challenge = NULL;
    }
    else if (choice >= 220U)
    {
        challenge = space;
    }
    else if (choice >= 200U)
    {
        challenge = Fuzz_Model.exchange[command].previousValue;
    }
    else if (choice >= 185U)
    {
        challenge =
            Fuzz_Model.exchange[Fuzz_Commands[choice % Fuzz_CommandCount]].issuedValue; /* ほかの組の問い */
    }
    else
    {
        /* 今の（使い終わったものも含む）問い */
    }
    return challenge;
}

static void BuildFrame(Incoming *incoming)
{
    const uint8_t choice = Fuzz_TakeByte();
    const uint8_t command = Fuzz_Commands[choice % Fuzz_CommandCount];
    uint8_t index = Fuzz_IsSender ? Bsw_Messages[command].challengeIndex : Bsw_Messages[command].startIndex;
    uint8_t payload[BSW_MAX_PAYLOAD] = {0};
    uint8_t space[CHALLENGE_LENGTH];
    const uint8_t *challenge = NULL;

    if (choice >= 210U)
    {
        index = choice % Bsw_MessageCount;
    }
    else if (choice >= 150U)
    {
        index = Fuzz_UpdateIndex;
    }
    else if ((!Fuzz_IsSender) && Fuzz_Model.exchange[command].issued)
    {
        index = command;
    }
    else
    {
        /* やり取りの次のフレーム */
    }
    const uint8_t *const key = ChooseKey(index);
    const uint64_t counter = ChooseCounter(index);

    incoming->choseOldKey = (key == Fuzz_Model.previousKey);
    ChoosePayload(index, payload);
    if (Bsw_Messages[index].role == BSW_ROLE_COMMAND)
    {
        challenge = ChooseChallenge(index, space);
    }
    incoming->frame.can_id = Bsw_Messages[index].canId;
    incoming->frame.len = (uint8_t)(SECPDU_OVERHEAD + Bsw_Messages[index].payloadLength);
    Fuzz_Seal(index, key, counter, challenge, payload, incoming->frame.data);
}

static void BreakFrame(Incoming *incoming)
{
    struct canfd_frame *const frame = &incoming->frame;
    const uint8_t choice = Fuzz_TakeByte();
    const uint8_t value = Fuzz_TakeByte();

    switch (choice % 8U)
    {
        case 0U:
            frame->len = value; /* 長さの欄だけを変える */
            break;
        case 1U:
            frame->can_id |= CAN_EFF_FLAG;
            break;
        case 2U:
            frame->can_id |= ((value % 2U) == 0U) ? CAN_RTR_FLAG : CAN_ERR_FLAG;
            break;
        case 3U:
            frame->can_id = Bsw_Messages[value % Bsw_MessageCount].canId;
            break;
        case 4U:
            incoming->size = ((value % 4U) == 0U) ? (ssize_t)CAN_MTU : (ssize_t)(value % (CANFD_MTU + 1U));
            break;
        default:
            frame->data[value % 64U] ^= (uint8_t)(1U << (choice >> 5U));
            break;
    }
}

static void RawFrame(Incoming *incoming)
{
    const uint8_t shape = Fuzz_TakeByte();
    const uint8_t id = Fuzz_TakeByte();

    incoming->frame.can_id =
        (id < 192U) ? Bsw_Messages[id % Bsw_MessageCount].canId : (uint32_t)TakeNumber(4U);
    incoming->frame.len = (shape < 128U) ? (uint8_t)((shape % 2U) == 0U ? 32U : 48U) : Fuzz_TakeByte();
    if (shape >= 240U)
    {
        incoming->size = (ssize_t)(Fuzz_TakeByte() % (CANFD_MTU + 1U));
    }
    for (uint32_t i = 0U; (i < incoming->frame.len) && (i < CANFD_MAX_DLEN); i++)
    {
        incoming->frame.data[i] = Fuzz_TakeByte();
    }
}

void Fuzz_ChooseFailure(uint8_t choice)
{
    Fuzz_FailCounter = (choice >= 208U) && (choice < 220U);
    Fuzz_FailKey = (choice >= 220U) && (choice < 232U);
    Fuzz_FailRandom = (choice >= 232U) && (choice < 244U);
    Fuzz_FailTx = (choice >= 244U);
}

uint32_t Fuzz_OpsLeft;
int Fuzz_ReadError;
bool Fuzz_HasFirst;
bool Fuzz_HasNext;
Incoming Fuzz_Current;

/* フレームの操作なら、Fuzz_Current に作って true */
bool Fuzz_MakeFrame(uint8_t op)
{
    bool made = true;

    (void)memset(&Fuzz_Current, 0, sizeof(Fuzz_Current));
    Fuzz_Current.size = (ssize_t)CANFD_MTU;
    if (op == OP_RAW)
    {
        RawFrame(&Fuzz_Current);
    }
    else if (op <= OP_BUILD_LAST)
    {
        BuildFrame(&Fuzz_Current);
    }
    else if (op == OP_BREAK)
    {
        BuildFrame(&Fuzz_Current);
        BreakFrame(&Fuzz_Current);
    }
    else if ((op == OP_REPLAY) && (Fuzz_AcceptedCount > 0U))
    {
        const uint32_t kept = (Fuzz_AcceptedCount < SLOTS) ? Fuzz_AcceptedCount : SLOTS;

        Fuzz_Current.frame = Fuzz_Accepted[Fuzz_TakeByte() % kept];
        Fuzz_Current.origin = FROM_REPLAY;
    }
    else if ((op == OP_UNSTASH) && (StashCount > 0U))
    {
        const uint32_t kept = (StashCount < SLOTS) ? StashCount : SLOTS;

        const uint32_t slot = Fuzz_TakeByte() % kept;

        Fuzz_Current.frame = Stash[slot];
        Fuzz_Current.wasValid = StashValid[slot];
        Fuzz_Current.origin = FROM_STASH;
    }
    else
    {
        made = false;
    }
    if (made)
    {
        const uint8_t choice = Fuzz_TakeByte();

        Fuzz_Current.failure = choice;
        Fuzz_HasNext = ((choice % 8U) == 7U);
        Fuzz_FrameCount++;
    }
    return made;
}

void Fuzz_FinishFrame(void)
{
    if (Fuzz_InFlight)
    {
        const Judgement judged = Fuzz_Judge(&Fuzz_Current);

        Fuzz_InFlight = false;
        if (Fuzz_Trace)
        {
            /* 表示だけなので、書けたかは見ない */
            (void)fprintf(stderr, "frame id=0x%x len=%u verdict=%d\n", Fuzz_Current.frame.can_id,
                          Fuzz_Current.frame.len, (int)judged.verdict);
        }
        Fuzz_RecordArrival(&judged);
        Fuzz_CheckBefore(&judged);
        Fuzz_ExpectFrame(&Fuzz_Current, &judged);
        Fuzz_CheckAfter();
    }
}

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
    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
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
    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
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
    Fuzz_NonceCount = Fuzz_AcceptedCount = StashCount = Fuzz_RandomCalls = 0U;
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
    for (uint8_t i = 0U; (slow >= 128U) && (i < Bsw_MessageCount); i++)
    {
        /* 半分の入力は、始めから保存が遅い。メッセージごとに散らす */
        ChooseSave(i, (uint8_t)(((slow % 128U) * 29U) + (i * 83U)));
    }
    Fuzz_UseSwc = (!Fuzz_IsSender) && ((motion % 4U) != 3U); /* 4つに1つは、車の状態をでたらめに決める */
    Fuzz_OpsLeft = MAX_OPS;
    Fuzz_InputDigest = 0xCBF29CE484222325U;

    Fuzz_Derive(Fuzz_StoredUnlockKey, CSM_KEY_LENGTH, KIND_UNLOCK_KEY, 0U);
    (void)memcpy(Fuzz_Model.unlockKey, Fuzz_StoredUnlockKey, CSM_KEY_LENGTH);
    (void)memcpy(Fuzz_Model.previousKey, Fuzz_StoredUnlockKey, CSM_KEY_LENGTH);
    Fuzz_StartTick = (clock >= 192U) ? (UINT32_MAX - (clock % 32U)) : 0U; /* 時計の値が一周する境目も試す */
    if (edge >= 200U)
    {
        const uint8_t index = edge % Bsw_MessageCount;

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
        Incoming made = {.size = (ssize_t)CANFD_MTU};

        BuildFrame(&made);
        Stash[StashCount % SLOTS] = made.frame;
        StashValid[StashCount % SLOTS] = (Fuzz_Judge(&made).verdict == ACCEPT);
        StashCount++;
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
        const uint8_t index = Fuzz_TakeByte() % Bsw_MessageCount;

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
    Input = data;
    Fuzz_InputLeft = size;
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
    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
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
    Fuzz_Digest = (Fuzz_Digest ^ Fuzz_InputDigest) * 0x100000001B3U;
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

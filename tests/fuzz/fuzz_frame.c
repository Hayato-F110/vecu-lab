/* 入力のバイト列から、届くフレームと、起こす失敗を作る */
#include <stdio.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Csm_Types.h"
#include "fuzz.h"

/* ---- 入力。足りなければ 0 ---- */
static const uint8_t *Input;
size_t Fuzz_InputLeft;

/* 送らずに取っておいたフレーム（止めておく攻撃） */
static struct canfd_frame Stash[SLOTS];
static bool StashValid[SLOTS];
static uint32_t StashCount;

/* 前の入力で取っておいたフレームは、忘れる */
void Fuzz_StartInput(const uint8_t *data, size_t size)
{
    Input = data;
    Fuzz_InputLeft = size;
    StashCount = 0U;
}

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
    Fuzz_Derive(&payload[UPDATE_KEY_AT], CSM_KEY_LENGTH, KIND_NEW_KEY, Fuzz_TakeByte());
    if (choice >= 245U)
    {
        (void)memcpy(&payload[UPDATE_KEY_AT], Fuzz_Model.previousKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 237U)
    {
        (void)memcpy(&payload[UPDATE_KEY_AT], Fuzz_UpdateKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 230U)
    {
        (void)memcpy(&payload[UPDATE_KEY_AT], Fuzz_SpeedKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 215U)
    {
        payload[UPDATE_ZEROS_AT + (Fuzz_TakeByte() % UPDATE_ZEROS)] = Fuzz_TakeByte();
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
        index = choice % Bsw_Ecu.messageCount;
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
    incoming->frame.len = (uint8_t)(COUNTER_BYTES + Bsw_Messages[index].payloadLength + TAG_BYTES);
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
            frame->can_id = Bsw_Messages[value % Bsw_Ecu.messageCount].canId;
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
        (id < 192U) ? Bsw_Messages[id % Bsw_Ecu.messageCount].canId : (uint32_t)TakeNumber(4U);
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

void Fuzz_StashFrame(void)
{
    Incoming made = {.size = (ssize_t)CANFD_MTU};

    BuildFrame(&made);
    Stash[StashCount % SLOTS] = made.frame;
    StashValid[StashCount % SLOTS] = (Fuzz_Judge(&made).verdict == ACCEPT);
    StashCount++;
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

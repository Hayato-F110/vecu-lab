/* 入力のバイト列から、届くフレームの中身（鍵・カウンター・問い・値）を選んで作る。
 * choice の境目は、正しい値が多く、壊した値が少しずつ出るように決めた。0 は、いつも正しい値 */
#include <string.h>

#include "fuzz_model.h"

#define WHOLE_COUNTER (8U)
#define SPEED_EDGE (249U) /* 範囲の境目（249〜255）の始め */
#define SPEED_EDGES (7U)  /* その数 */
#define PLACE_MASK (7U)   /* 中身の始めの8バイトのどれか */
#define BREAK_MASK (7U)   /* 壊し方は8通り */
#define BREAK_BIT_SHIFT (5U)
#define DATA_MASK (63U)
#define SIZES (73U)

_Static_assert(DATA_MASK == (CANFD_MAX_DLEN - 1U), "DATA_MASK の値");
_Static_assert(SIZES == (CANFD_MTU + 1U), "SIZES の値");

static const uint8_t *ChooseKey(uint8_t index);
static uint64_t StaleCounter(uint8_t choice, uint64_t last);
static uint64_t ChooseCounter(uint8_t index);
static void PutUsedKey(uint8_t choice, uint8_t *place);
static void ChooseUpdatePayload(uint8_t *payload);
static void ChooseValue(uint8_t index, uint8_t *payload);
static void ChoosePayload(uint8_t index, uint8_t *payload);
static const uint8_t *IssuedChallenge(uint8_t command, uint8_t choice);
static const uint8_t *ChooseChallenge(uint8_t command, uint8_t *space);
static uint8_t ChooseMessage(void);
static void BreakId(struct canfd_frame *frame, uint8_t value);
static uint32_t BrokenSize(uint8_t value);

static const uint8_t *ChooseKey(uint8_t index)
{
    const FuzzSetup *setup;
    const Model *model;
    const uint8_t *key;
    uint8_t choice;

    setup = Fuzz_GetSetup();
    model = Fuzz_GetModel();
    choice = Fuzz_TakeByte();
    key = Fuzz_ModelKey(Bsw_Messages[index].keyId);
    if (choice >= 245U)
    {
        key = setup->peerKey;
    }
    else if (choice >= 240U)
    {
        key = setup->updateKey;
    }
    else if (choice >= 235U)
    {
        key = setup->speedKey;
    }
    else if (choice >= 225U)
    {
        key = model->unlockKey;
    }
    else if (choice >= 200U)
    {
        key = model->previousKey;
    }
    else
    {
        /* 正しい鍵 */
    }
    return key;
}

/* 使い終わった番号か、次の番号 */
static uint64_t StaleCounter(uint8_t choice, uint64_t last)
{
    uint64_t counter;

    if (choice >= 205U)
    {
        counter = last - 1U;
    }
    else if (choice >= 195U)
    {
        counter = last;
    }
    else
    {
        counter = last + 1U;
    }
    return counter;
}

static uint64_t ChooseCounter(uint8_t index)
{
    uint64_t last;
    uint64_t counter;
    uint8_t choice;

    choice = Fuzz_TakeByte();
    last = Fuzz_LastCounter(index);
    counter = last + 1U; /* 次の値 */
    if (choice >= 250U)
    {
        counter = Fuzz_TakeNumber(WHOLE_COUNTER);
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
        counter = Fuzz_TakeByte(); /* 少し先 */
        counter = last + 1U + counter;
    }
    else
    {
        counter = StaleCounter(choice, last);
    }
    return counter;
}

/* 新しい鍵として、すでに使っている鍵を入れる */
static void PutUsedKey(uint8_t choice, uint8_t *place)
{
    const FuzzSetup *setup;
    const Model *model;
    const uint8_t *used;
    uint8_t given;

    if (place != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    model = Fuzz_GetModel();
    if (choice >= 245U)
    {
        used = model->previousKey;
    }
    else if (choice >= 237U)
    {
        used = setup->updateKey;
    }
    else
    {
        used = setup->speedKey;
    }
    (void)memcpy(place, used, CSM_KEY_LENGTH);
}

static void ChooseUpdatePayload(uint8_t *payload)
{
    const FuzzSetup *setup;
    uint64_t seed;
    uint8_t choice;
    uint8_t number;
    uint8_t at;
    uint8_t given;

    if (payload != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    choice = Fuzz_TakeByte();
    number = Fuzz_TakeByte();
    payload[0] = setup->unlockKeyId;
    seed = Fuzz_Seed(KIND_NEW_KEY, number);
    Fuzz_Derive(&payload[UPDATE_KEY_AT], CSM_KEY_LENGTH, seed);
    if (choice >= 230U)
    {
        PutUsedKey(choice, &payload[UPDATE_KEY_AT]);
    }
    else if (choice >= 215U)
    {
        number = Fuzz_TakeByte();
        at = Fuzz_TakePick(UPDATE_ZEROS);
        payload[UPDATE_ZEROS_AT + at] = number;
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

/* 要求と、開始の合図の中身 */
static void ChooseValue(uint8_t index, uint8_t *payload)
{
    uint8_t choice;
    uint8_t edge;
    uint8_t isEdge;
    uint8_t given;

    if (payload != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    choice = Fuzz_TakeByte();
    if ((uint8_t)(Bsw_Messages[index].role == BSW_ROLE_COMMAND))
    {
        payload[0] = TRUE;
    }
    else
    {
        payload[0] = FALSE;
    }
    isEdge = Fuzz_IsSpeed(index);
    if ((isEdge == TRUE) && (choice >= 120U) && (choice < 200U))
    {
        isEdge = TRUE;
    }
    else
    {
        isEdge = FALSE;
    }
    if (isEdge == TRUE)
    {
        edge = Fuzz_TakePick(SPEED_EDGES);
        payload[0] = (uint8_t)(SPEED_EDGE + edge);
    }
    else if (choice >= 200U)
    {
        payload[choice & PLACE_MASK] = Fuzz_TakeByte();
    }
    else
    {
        /* 決まりどおり */
    }
}

static void ChoosePayload(uint8_t index, uint8_t *payload)
{
    Bsw_MessageRole role;
    uint64_t seed;
    uint8_t number;
    uint8_t given;

    if (payload != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    role = Bsw_Messages[index].role;
    if (role == BSW_ROLE_KEY_UPDATE)
    {
        ChooseUpdatePayload(payload);
    }
    else if (role == BSW_ROLE_COMMAND)
    {
        ChooseValue(index, payload);
    }
    else if (role == BSW_ROLE_START)
    {
        ChooseValue(index, payload);
    }
    else
    {
        number = Fuzz_TakeByte();
        seed = Fuzz_Seed(KIND_FILL, number);
        Fuzz_Derive(payload, Bsw_Messages[index].payloadLength, seed);
    }
}

/* 今の（使い終わったものも含む）問いか、ほかの組の問い */
static const uint8_t *IssuedChallenge(uint8_t command, uint8_t choice)
{
    const FuzzSetup *setup;
    const Model *model;
    uint8_t from;

    setup = Fuzz_GetSetup();
    model = Fuzz_GetModel();
    from = command;
    if (choice >= 185U)
    {
        from = Fuzz_Pick(choice, setup->commandCount);
        from = setup->commands[from];
    }
    else
    {
        /* この組の問い */
    }
    return model->exchange[from].issuedValue;
}

/* 問いを使う要求だけ。NULL は、問いを認証の計算に含めない */
static const uint8_t *ChooseChallenge(uint8_t command, uint8_t *space)
{
    const Model *model;
    const uint8_t *challenge;
    uint64_t seed;
    uint8_t choice;
    uint8_t number;
    uint8_t given;

    if (space != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    model = Fuzz_GetModel();
    choice = Fuzz_TakeByte();
    (void)memset(space, 0, CHALLENGE_LENGTH);
    challenge = space; /* 全部 0 か、でたらめな値 */
    if (choice >= 245U)
    {
        number = Fuzz_TakeByte();
        seed = Fuzz_Seed(KIND_FILL, number);
        Fuzz_Derive(space, CHALLENGE_LENGTH, seed);
    }
    else if (choice >= 235U)
    {
        challenge = NULL;
    }
    else if (choice >= 220U)
    {
        /* 全部 0 */
    }
    else if (choice >= 200U)
    {
        challenge = model->exchange[command].previousValue;
    }
    else
    {
        challenge = IssuedChallenge(command, choice);
    }
    return challenge;
}

/* 多くは、やり取りの次のフレームを選ぶ */
static uint8_t ChooseMessage(void)
{
    const FuzzSetup *setup;
    const Model *model;
    uint8_t choice;
    uint8_t command;
    uint8_t index;

    setup = Fuzz_GetSetup();
    model = Fuzz_GetModel();
    choice = Fuzz_TakeByte();
    index = Fuzz_Pick(choice, setup->commandCount);
    command = setup->commands[index];
    if (choice >= 210U)
    {
        index = Fuzz_Pick(choice, Bsw_Ecu.messageCount);
    }
    else if (choice >= 150U)
    {
        index = setup->updateIndex;
    }
    else if (setup->isSender == TRUE)
    {
        index = Bsw_Messages[command].challengeIndex;
    }
    else if (model->exchange[command].issued == TRUE)
    {
        index = command;
    }
    else
    {
        index = Bsw_Messages[command].startIndex;
    }
    return index;
}

void Fuzz_BuildFrame(IncomingFrame *incoming)
{
    static uint8_t payload[BSW_MAX_PAYLOAD];
    static uint8_t space[CHALLENGE_LENGTH];
    const Model *model;
    SealInput with;
    uint8_t given;

    if (incoming != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    model = Fuzz_GetModel();
    (void)memset(payload, 0, BSW_MAX_PAYLOAD);
    with.index = ChooseMessage();
    with.cipher = ChooseKey(with.index);
    with.counter = ChooseCounter(with.index);
    with.challenge = NULL;
    if (with.cipher == model->previousKey)
    {
        incoming->choseOldKey = TRUE;
    }
    else
    {
        incoming->choseOldKey = FALSE;
    }
    ChoosePayload(with.index, payload);
    if (Bsw_Messages[with.index].role == BSW_ROLE_COMMAND)
    {
        with.challenge = ChooseChallenge(with.index, space);
    }
    else
    {
        /* 問いを使わない */
    }
    incoming->frame.can_id = Bsw_Messages[with.index].canId;
    incoming->frame.len = Fuzz_FrameLength(with.index);
    Fuzz_Seal(with, payload, incoming->frame.data);
}

/* CAN ID に、2種類の印のどちらかを付ける */
static void BreakId(struct canfd_frame *frame, uint8_t value)
{
    uint32_t mark;
    uint8_t odd;
    uint8_t given;

    if (frame != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    mark = CAN_ERR_FLAG;
    odd = value & 1U;
    if (odd == 0U)
    {
        mark = CAN_RTR_FLAG;
    }
    else
    {
        /* 誤りの印 */
    }
    frame->can_id |= mark;
}

/* CAN FD でない短いフレームか、途中で切れた長さ */
static uint32_t BrokenSize(uint8_t value)
{
    uint32_t size;
    uint8_t kind;

    size = Fuzz_Pick(value, SIZES);
    kind = value & 3U;
    if (kind == 0U)
    {
        size = CAN_MTU;
    }
    else
    {
        /* 途中で切れた長さ */
    }
    return size;
}

void Fuzz_BreakFrame(IncomingFrame *incoming)
{
    struct canfd_frame *frame;
    uint8_t choice;
    uint8_t value;
    uint8_t other;
    uint8_t given;

    if (incoming != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    frame = &incoming->frame;
    choice = Fuzz_TakeByte();
    value = Fuzz_TakeByte();
    switch (choice & BREAK_MASK)
    {
        case 0U:
            frame->len = value; /* 長さの欄だけを変える */
            break;
        case 1U:
            frame->can_id |= CAN_EFF_FLAG;
            break;
        case 2U:
            BreakId(frame, value);
            break;
        case 3U:
            other = Fuzz_Pick(value, Bsw_Ecu.messageCount);
            frame->can_id = Bsw_Messages[other].canId;
            break;
        case 4U:
            incoming->size = BrokenSize(value);
            break;
        default:
            frame->data[value & DATA_MASK] ^= (uint8_t)(1U << (choice >> BREAK_BIT_SHIFT));
            break;
    }
}

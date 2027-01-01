/* 入力のバイト列から、届くフレームの中身（鍵・カウンター・問い・値）を選んで作る。
 * choice の境目は、正しい値が多く、壊した値が少しずつ出るように決めた。0 は、いつも正しい値 */
#include <string.h>

#include "fuzz_model.h"

#define WHOLE_COUNTER (8U)
#define SPEED_EDGE (249U) /* 範囲の境目（249〜255）の始め */
#define SPEED_EDGES (7U)  /* その数 */
#define PLACE_MASK (7U)   /* 中身の始めの8バイトのどれか */

/* 種類の選び方。1バイトの値が、大きいほうから順に見て、その数以上なら選ぶ（例：245〜255 なら 256 分の 11）。
 * どれでもなければ、正しいものか、やり取りの次のもの */
/* 鍵 */
#define KEY_PEER_FROM (245U)
#define KEY_UPDATE_FROM (240U)
#define KEY_SPEED_FROM (235U)
#define KEY_UNLOCK_FROM (225U)
#define KEY_PREVIOUS_FROM (200U)
/* カウンター */
#define COUNTER_ANY_FROM (250U)
#define COUNTER_MAX_FROM (245U)
#define COUNTER_RESERVE_AHEAD_FROM (235U)
#define COUNTER_AHEAD_FROM (215U)
#define COUNTER_OLDER_FROM (205U)
#define COUNTER_LAST_FROM (195U)
/* 鍵の更新の中身 */
#define UPDATE_USED_KEY_FROM (230U)
#define UPDATE_NOT_ZERO_FROM (215U)
#define UPDATE_KEY_ID_FROM (200U)
#define USED_PREVIOUS_FROM (245U)
#define USED_UPDATE_FROM (237U)
/* 要求と車速の中身 */
#define VALUE_ANY_FROM (200U)
#define VALUE_SPEED_EDGE_FROM (120U)
/* 問い */
#define CHALLENGE_ANY_FROM (245U)
#define CHALLENGE_NONE_FROM (235U)
#define CHALLENGE_ZERO_FROM (220U)
#define CHALLENGE_PREVIOUS_FROM (200U)
#define CHALLENGE_OTHER_FROM (185U)
/* メッセージ */
#define MESSAGE_ANY_FROM (210U)
#define MESSAGE_UPDATE_FROM (150U)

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
static uint64_t NewKeySeed(void);
static uint8_t IsOldKey(const uint8_t *cipher);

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
    if (choice >= KEY_PEER_FROM)
    {
        key = setup->peerKey;
    }
    else if (choice >= KEY_UPDATE_FROM)
    {
        key = setup->updateKey;
    }
    else if (choice >= KEY_SPEED_FROM)
    {
        key = setup->speedKey;
    }
    else if (choice >= KEY_UNLOCK_FROM)
    {
        key = model->unlockKey;
    }
    else if (choice >= KEY_PREVIOUS_FROM)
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

    if (choice >= COUNTER_OLDER_FROM)
    {
        counter = last - 1U;
    }
    else if (choice >= COUNTER_LAST_FROM)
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
    if (choice >= COUNTER_ANY_FROM)
    {
        counter = Fuzz_TakeNumber(WHOLE_COUNTER);
    }
    else if (choice >= COUNTER_MAX_FROM)
    {
        counter = UINT64_MAX;
    }
    else if (choice >= COUNTER_RESERVE_AHEAD_FROM)
    {
        counter = last + COUNTER_RESERVE;
    }
    else if (choice >= COUNTER_AHEAD_FROM)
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

    if (place != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    model = Fuzz_GetModel();
    if (choice >= USED_PREVIOUS_FROM)
    {
        used = model->previousKey;
    }
    else if (choice >= USED_UPDATE_FROM)
    {
        used = setup->updateKey;
    }
    else
    {
        used = setup->speedKey;
    }
    (void)memcpy(place, used, CSM_KEY_LENGTH);
}

/* 新しい鍵を作る元の値 */
static uint64_t NewKeySeed(void)
{
    uint64_t seed;
    uint8_t number;

    number = Fuzz_TakeByte();
    seed = Fuzz_Seed(KIND_NEW_KEY, number);
    return seed;
}

static void ChooseUpdatePayload(uint8_t *payload)
{
    const FuzzSetup *setup;
    uint64_t seed;
    uint8_t choice;
    uint8_t number;
    uint8_t at;

    if (payload != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    choice = Fuzz_TakeByte();
    seed = NewKeySeed();
    payload[0] = setup->unlockKeyId;
    Fuzz_Derive(&payload[UPDATE_KEY_AT], CSM_KEY_LENGTH, seed);
    if (choice >= UPDATE_USED_KEY_FROM)
    {
        PutUsedKey(choice, &payload[UPDATE_KEY_AT]);
    }
    else if (choice >= UPDATE_NOT_ZERO_FROM)
    {
        number = Fuzz_TakeByte();
        at = Fuzz_TakePick(UPDATE_ZEROS);
        payload[UPDATE_ZEROS_AT + at] = number;
    }
    else if (choice >= UPDATE_KEY_ID_FROM)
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
    uint8_t isSpeed;

    if (payload != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    choice = Fuzz_TakeByte();
    if (Bsw_Messages[index].role == BSW_ROLE_COMMAND)
    {
        payload[0] = TRUE;
    }
    else
    {
        payload[0] = FALSE;
    }
    isSpeed = Fuzz_IsSpeed(index);
    if (choice >= VALUE_ANY_FROM)
    {
        payload[choice & PLACE_MASK] = Fuzz_TakeByte();
    }
    else if ((isSpeed == TRUE) && (choice >= VALUE_SPEED_EDGE_FROM))
    {
        edge = Fuzz_TakePick(SPEED_EDGES);
        payload[0] = (uint8_t)(SPEED_EDGE + edge);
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

    if (payload != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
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

/* 1つ前の問いか、今の（使い終わったものも含む）問いか、ほかの組の問い */
static const uint8_t *IssuedChallenge(uint8_t command, uint8_t choice)
{
    const FuzzSetup *setup;
    const Model *model;
    const uint8_t *challenge;
    uint8_t from;

    setup = Fuzz_GetSetup();
    model = Fuzz_GetModel();
    challenge = model->exchange[command].issuedValue;
    if (choice >= CHALLENGE_PREVIOUS_FROM)
    {
        challenge = model->exchange[command].previousValue;
    }
    else if (choice >= CHALLENGE_OTHER_FROM)
    {
        from = Fuzz_Pick(choice, setup->commandCount);
        from = setup->commands[from];
        challenge = model->exchange[from].issuedValue;
    }
    else
    {
        /* この組の問い */
    }
    return challenge;
}

/* 問いを使う要求だけ。NULL は、問いを認証の計算に含めない */
static const uint8_t *ChooseChallenge(uint8_t command, uint8_t *space)
{
    const uint8_t *challenge;
    uint64_t seed;
    uint8_t choice;
    uint8_t number;

    if (space != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    choice = Fuzz_TakeByte();
    explicit_bzero(space, CHALLENGE_LENGTH);
    challenge = space; /* 全部 0 か、でたらめな値 */
    if (choice >= CHALLENGE_ANY_FROM)
    {
        number = Fuzz_TakeByte();
        seed = Fuzz_Seed(KIND_FILL, number);
        Fuzz_Derive(space, CHALLENGE_LENGTH, seed);
    }
    else if (choice >= CHALLENGE_NONE_FROM)
    {
        challenge = NULL;
    }
    else if (choice >= CHALLENGE_ZERO_FROM)
    {
        /* 全部 0 */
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
    if (choice >= MESSAGE_ANY_FROM)
    {
        index = Fuzz_Pick(choice, Bsw_Ecu.messageCount);
    }
    else if (choice >= MESSAGE_UPDATE_FROM)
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

static uint8_t IsOldKey(const uint8_t *cipher)
{
    const Model *model;
    uint8_t result;

    model = Fuzz_GetModel();
    if ((cipher != NULL) && (cipher == model->previousKey))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

void Fuzz_BuildFrame(IncomingFrame *incoming)
{
    static uint8_t payload[BSW_MAX_PAYLOAD];
    static uint8_t space[CHALLENGE_LENGTH];
    SealInput with;

    if (incoming != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    explicit_bzero(payload, BSW_MAX_PAYLOAD);
    with.index = ChooseMessage();
    with.cipher = ChooseKey(with.index);
    with.counter = ChooseCounter(with.index);
    with.challenge = NULL;
    incoming->choseOldKey = IsOldKey(with.cipher);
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
    explicit_bzero(payload, BSW_MAX_PAYLOAD);
    explicit_bzero(space, CHALLENGE_LENGTH);
}

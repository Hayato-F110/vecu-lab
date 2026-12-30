/* 模型：保存が終わったフレームを、役割ごとに渡したときに起きるはずのこと */
#include <string.h>

#include "BswM.h"
#include "KeyM.h"
#include "fuzz_model.h"

/* SWC の値の範囲（config/system.yaml） */
#define SPEED_HIGHEST (250U)
#define SPEED_UNKNOWN (254U)
#define REQUEST_UNLOCK (1U) /* いちばん大きい値でもある */

static void NoteIssued(uint8_t command, const uint8_t *value);
static void ExpectChallenge(uint8_t index, uint8_t command);
static bool ExpectStart(const Judgement *judged);
static void SawAnswer(uint8_t command, bool sent);
static void ExpectAnswer(const Judgement *judged);
static void MarkQueueReplaced(void);
static void ExpectKeyReplaced(const Judgement *judged);
static void ExpectKeyStore(const Judgement *judged);
static bool ExpectUpdate(const PendingFrame *pending);
static bool SeeSpeed(uint8_t speed);
static bool SeeRequest(uint8_t request);
static bool ExpectRte(const Judgement *judged);

/* 問いを送れた。ここから、有効期間を数える */
static void NoteIssued(uint8_t command, const uint8_t *value)
{
    Model *model;
    ExchangeState *exchange;
    const World *world;
    bool given;

    given = (value != NULL);
    Fuzz_Require(given);
    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    exchange = &model->exchange[command];
    (void)memcpy(exchange->previousValue, exchange->issuedValue, CHALLENGE_LENGTH);
    (void)memcpy(exchange->issuedValue, value, CHALLENGE_LENGTH);
    exchange->issuedTick = world->tick;
    exchange->issued = true;
    Fuzz_Saw("CHALLENGE_SENT");
    Fuzz_SawBoth(Fuzz_IsIssued, "BOTH_CHALLENGES_ACTIVE");
}

/* 新しい問いを作って送る */
static void ExpectChallenge(uint8_t index, uint8_t command)
{
    static uint8_t value[CHALLENGE_LENGTH];
    Model *model;
    const World *world;
    Sending what;
    uint64_t seed;
    bool sent;
    bool given;

    given = (command < BSW_MAX_MESSAGES);
    Fuzz_Require(given);
    model = Fuzz_EditModel();
    world = Fuzz_GetWorld();
    model->exchange[command].issued = false;
    what.payload = value;
    what.challenge = NULL;
    what.index = index;
    sent = false;
    if (world->fail.random == true)
    {
        Fuzz_ExpectEvent("RANDOM_FAILED", Bsw_Messages[index].name);
    }
    else
    {
        model->randomCalls = Fuzz_Next(model->randomCalls);
        seed = Fuzz_Seed(KIND_RANDOM, model->randomCalls);
        Fuzz_Derive(value, CHALLENGE_LENGTH, seed);
        sent = Fuzz_ExpectSend(what);
    }
    if (sent == true)
    {
        NoteIssued(command, value);
    }
    else
    {
        /* 送れなかった問いは使わない */
    }
}

/* 開始の合図。中身が決まりどおり（全部 0）なら true */
static bool ExpectStart(const Judgement *judged)
{
    uint8_t command;
    bool valid;
    bool given;

    given = (judged != NULL);
    Fuzz_Require(given);
    valid = Fuzz_IsZero(judged->payload, Bsw_Messages[judged->index].payloadLength);
    if (valid == true)
    {
        command = Fuzz_CommandOf(judged->index);
        ExpectChallenge(Bsw_Messages[judged->index].challengeIndex, command);
    }
    else
    {
        /* 問いを作らない */
    }
    return valid;
}

/* 答えを送れた場面まで届いたか */
static void SawAnswer(uint8_t command, bool sent)
{
    const char *sight;
    bool isSpeed;

    isSpeed = Fuzz_IsSpeed(command);
    sight = "COMMAND_SENT";
    if (isSpeed == true)
    {
        sight = "SPEED_SENT";
    }
    else
    {
        /* 解錠の要求 */
    }
    if (sent == true)
    {
        Fuzz_Saw(sight);
    }
    else
    {
        /* 送れなかった */
    }
}

/* 問い：待っている操作があれば、答えて送る */
static void ExpectAnswer(const Judgement *judged)
{
    Model *model;
    ExchangeState *exchange;
    Sending what;
    bool sent;
    bool given;

    given = (judged != NULL);
    Fuzz_Require(given);
    model = Fuzz_EditModel();
    what.index = Fuzz_CommandOf(judged->index);
    given = (what.index < BSW_MAX_MESSAGES);
    Fuzz_Require(given);
    exchange = &model->exchange[what.index];
    what.payload = exchange->waitingPayload;
    what.challenge = judged->payload;
    sent = exchange->waiting && exchange->arrived;
    if (sent == true)
    {
        exchange->waiting = false;
        exchange->arrived = false;
        sent = Fuzz_ExpectSend(what);
        SawAnswer(what.index, sent);
    }
    else
    {
        Fuzz_ExpectEvent("CHALLENGE_UNEXPECTED", Bsw_Messages[judged->index].name);
    }
}

/* 前の鍵で守ったフレームは渡さない（SWR-033） */
static void MarkQueueReplaced(void)
{
    const FuzzSetup *setup;
    Model *model;
    PendingFrame *pending;
    uint32_t i;

    setup = Fuzz_GetSetup();
    model = Fuzz_EditModel();
    for (i = 0U; i < model->queueCount; i++)
    {
        pending = &model->queue[i];
        if (Bsw_Messages[pending->judged.index].keyId == setup->unlockKeyId)
        {
            pending->keyReplaced = true;
        }
        else
        {
            /* 別の鍵 */
        }
    }
}

/* 鍵を替えたあと：前の鍵で守ったものを捨て、返事を送る */
static void ExpectKeyReplaced(const Judgement *judged)
{
    static uint8_t status[KEYM_STATUS_LENGTH];
    Model *model;
    Sending what;
    bool sent;
    bool given;

    given = (judged != NULL);
    Fuzz_Require(given);
    model = Fuzz_EditModel();
    (void)memcpy(model->previousKey, model->unlockKey, CSM_KEY_LENGTH);
    (void)memcpy(model->unlockKey, &judged->payload[UPDATE_KEY_AT], CSM_KEY_LENGTH);
    model->keyChanges = Fuzz_Next(model->keyChanges);
    Fuzz_ForgetExchanges(); /* 前の鍵のときの問いと待ち。車速の組も、いっしょに捨てる */
    MarkQueueReplaced();
    Fuzz_ExpectEvent("KEY_UPDATED", Bsw_Messages[judged->index].name);
    Fuzz_PutNumber(status, judged->counter, KEYM_STATUS_LENGTH);
    what.payload = status;
    what.challenge = NULL;
    what.index = Bsw_Messages[judged->index].statusIndex;
    sent = Fuzz_ExpectSend(what);
    if (sent == true)
    {
        Fuzz_Saw("STATUS_SENT");
    }
    else
    {
        /* 返事は送れなくても、鍵は替わっている */
    }
}

static void ExpectKeyStore(const Judgement *judged)
{
    const FuzzSetup *setup;
    const World *world;
    Item *item;
    bool given;

    given = (judged != NULL);
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    world = Fuzz_GetWorld();
    item = Fuzz_AddExpected(ITEM_KEY);
    item->id = setup->unlockKeyId;
    item->ok = (world->fail.keySave == false);
    item->length = CSM_KEY_LENGTH;
    (void)memcpy(item->data, &judged->payload[UPDATE_KEY_AT], CSM_KEY_LENGTH);
    if (item->ok == true)
    {
        ExpectKeyReplaced(judged);
    }
    else
    {
        Fuzz_ExpectEvent("KEY_STORE_FAILED", Bsw_Messages[judged->index].name);
    }
}

/* 鍵の更新。中身が決まりどおりなら true */
static bool ExpectUpdate(const PendingFrame *pending)
{
    const Model *model;
    uint8_t motion;
    bool valid;
    bool given;

    given = (pending != NULL);
    Fuzz_Require(given);
    model = Fuzz_GetModel();
    /* 届いた時点と渡す時点の、両方とも停車中でなければ断る（SWR-036） */
    motion = pending->motion;
    if (motion == BSWM_MOTION_STOPPED)
    {
        motion = model->motion;
    }
    else
    {
        /* 届いた時点で、停車中でなかった */
    }
    valid = Fuzz_IsUpdateValid(pending->judged.payload);
    if (valid == false)
    {
        /* 中身の誤り。呼んだ側が記録する */
    }
    else if (motion == BSWM_MOTION_MOVING)
    {
        Fuzz_ExpectEvent("KEY_UPDATE_DENIED_MOVING", Bsw_Messages[pending->judged.index].name);
    }
    else if (motion != BSWM_MOTION_STOPPED)
    {
        Fuzz_ExpectEvent("KEY_UPDATE_DENIED_SPEED_UNKNOWN", Bsw_Messages[pending->judged.index].name);
    }
    else
    {
        ExpectKeyStore(&pending->judged);
    }
    return valid;
}

/* VehicleSpeed：0〜250 km/h と、分からない（254） */
static bool SeeSpeed(uint8_t speed)
{
    const char *sight;
    bool valid;

    valid = (speed <= SPEED_HIGHEST) || (speed == SPEED_UNKNOWN);
    sight = "SPEED_OUT_OF_RANGE";
    if (valid == true)
    {
        sight = "SPEED_DELIVERED";
    }
    else
    {
        /* 範囲の外 */
    }
    Fuzz_Saw(sight);
    return valid;
}

/* KeyRequest：NONE か UNLOCK */
static bool SeeRequest(uint8_t request)
{
    bool valid;

    valid = (request <= REQUEST_UNLOCK);
    if (request == REQUEST_UNLOCK)
    {
        Fuzz_Saw("UNLOCK_DELIVERED");
    }
    else
    {
        /* 解錠しない */
    }
    return valid;
}

/* SWC への受け渡し。値の範囲は、生成した RTE が確かめる。範囲の中なら true */
static bool ExpectRte(const Judgement *judged)
{
    Item *item;
    bool valid;
    bool isSpeed;
    bool given;

    given = (judged != NULL);
    Fuzz_Require(given);
    item = Fuzz_AddExpected(ITEM_RTE);
    item->id = judged->index;
    item->length = Bsw_Messages[judged->index].payloadLength;
    (void)memcpy(item->data, judged->payload, item->length);
    isSpeed = Fuzz_IsSpeed(judged->index);
    if (isSpeed == true)
    {
        valid = SeeSpeed(judged->payload[0]);
    }
    else
    {
        valid = SeeRequest(judged->payload[0]);
    }
    return valid;
}

void Fuzz_ExpectDelivery(const PendingFrame *pending)
{
    const Judgement *judged;
    const Bsw_MessageConfig *message;
    bool valid;
    bool given;

    given = (pending != NULL);
    Fuzz_Require(given);
    judged = &pending->judged;
    message = &Bsw_Messages[judged->index];
    valid = true;
    switch (message->role)
    {
        case BSW_ROLE_START:
            valid = ExpectStart(judged);
            break;
        case BSW_ROLE_CHALLENGE:
            ExpectAnswer(judged);
            break;
        case BSW_ROLE_KEY_UPDATE:
            valid = ExpectUpdate(pending);
            break;
        case BSW_ROLE_PLAIN:
        case BSW_ROLE_COMMAND:
        default:
            valid = ExpectRte(judged);
            break;
    }
    if (valid == false)
    {
        Fuzz_ExpectEvent("PAYLOAD_INVALID", message->name);
    }
    else
    {
        /* 決まりどおり */
    }
}

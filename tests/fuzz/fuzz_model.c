/* 模型：docs/standard/ の 01-architecture.md と 02-requirements.md
 * から、1つの操作で起きるはずのことを並べる。 SecPdu.c
 * とは別に書いた。ここには、状態と、暗号・送信・保存の決まりを置く */
#include <string.h>

#include "Crypto.h"
#include "fuzz_model.h"

/* 暗号の入力の形（docs/standard/02-requirements.md）。
 * nonce：[data_id 2][0 が 2][カウンター 8]、AAD：[CAN ID 4][data_id 2][問い 8（あれば）] */
#define NONCE_COUNTER_AT (4U)
#define AAD_BASE (6U)
#define AAD_FULL (AAD_BASE + CHALLENGE_LENGTH)
#define DATA_ID_BITS (16U)
#define LAST_COUNTER (UINT64_MAX - COUNTER_RESERVE) /* これより大きければ、使い切った */
#define HALF_RESERVE (COUNTER_RESERVE >> 1U)

typedef struct
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[AAD_FULL];
    uint8_t spare[2]; /* 大きさを4の倍数にそろえる */
} AeadSpace;

static Model Now;
static AeadSpace Space;

static Csm_AeadInput PrepareAead(uint8_t index, uint64_t counter, const uint8_t *challenge);
static bool ExpectReserve(uint8_t index);
static bool ExpectTx(Sending what);

const Model *Fuzz_GetModel(void)
{
    return &Now;
}

Model *Fuzz_EditModel(void)
{
    return &Now;
}

const uint8_t *Fuzz_ModelKey(uint8_t keyId)
{
    const FuzzSetup *setup;
    const uint8_t *key;

    setup = Fuzz_GetSetup();
    key = setup->updateKey;
    if (keyId == setup->unlockKeyId)
    {
        key = Now.unlockKey;
    }
    else if (keyId == setup->speedKeyId)
    {
        key = setup->speedKey;
    }
    else
    {
        /* 更新用の鍵 */
    }
    return key;
}

static Csm_AeadInput PrepareAead(uint8_t index, uint64_t counter, const uint8_t *challenge)
{
    const Bsw_MessageConfig *message;
    Csm_AeadInput in;
    uint64_t head;

    message = &Bsw_Messages[index];
    head = (uint64_t)message->dataId << DATA_ID_BITS;
    Fuzz_PutNumber(Space.nonce, head, NONCE_COUNTER_AT);
    Fuzz_PutNumber(&Space.nonce[NONCE_COUNTER_AT], counter, COUNTER_BYTES);
    head = ((uint64_t)message->canId << DATA_ID_BITS) | message->dataId;
    Fuzz_PutNumber(Space.aad, head, AAD_BASE);
    in.nonce = Space.nonce;
    in.aad = Space.aad;
    in.aadLength = AAD_BASE;
    in.input = NULL;
    in.inputLength = message->payloadLength;
    in.tag = NULL;
    if (challenge != NULL)
    {
        (void)memcpy(&Space.aad[AAD_BASE], challenge, CHALLENGE_LENGTH);
        in.aadLength = AAD_FULL;
    }
    else
    {
        /* 問いを使わないメッセージ */
    }
    return in;
}

void Fuzz_Seal(SealInput with, const uint8_t *payload, uint8_t *frame)
{
    Csm_AeadInput in;
    Csm_AeadOutput out;
    Std_ReturnType result;
    bool given;

    given = (payload != NULL) && (frame != NULL);
    Fuzz_Require(given);
    in = PrepareAead(with.index, with.counter, with.challenge);
    in.input = payload;
    out.data = &frame[COUNTER_BYTES];
    out.tag = &frame[COUNTER_BYTES + in.inputLength];
    Fuzz_PutNumber(frame, with.counter, COUNTER_BYTES);
    result = Crypto_Encrypt(with.cipher, in, out);
    given = (result == E_OK);
    Fuzz_Require(given);
}

bool Fuzz_Unseal(SealInput with, const uint8_t *frame, uint8_t *payload)
{
    Csm_AeadInput in;
    Std_ReturnType result;
    uint64_t counter;
    bool opened;
    bool given;

    given = (payload != NULL) && (frame != NULL);
    Fuzz_Require(given);
    counter = Fuzz_GetNumber(frame, COUNTER_BYTES);
    in = PrepareAead(with.index, counter, with.challenge);
    in.input = &frame[COUNTER_BYTES];
    in.tag = &frame[COUNTER_BYTES + in.inputLength];
    result = Crypto_Decrypt(with.cipher, in, payload);
    opened = (result == E_OK);
    return opened;
}

void Fuzz_ExpectEvent(const char *event, const char *source)
{
    Item *item;
    bool given;

    given = (event != NULL) && (source != NULL);
    Fuzz_Require(given);
    item = Fuzz_AddExpected(ITEM_EVENT);
    item->event = event;
    item->source = source;
    Fuzz_Saw(event);
}

bool Fuzz_ExpectStore(uint8_t index, uint64_t value)
{
    const World *world;
    Item *item;

    world = Fuzz_GetWorld();
    item = Fuzz_AddExpected(ITEM_COUNTER);
    item->id = Bsw_Messages[index].dataId;
    item->value = value;
    item->length = 1U;
    item->ok = (world->fail.counter == false);
    if (item->ok == true)
    {
        Now.stored[index] = value;
        Now.exists[index] = true;
    }
    else
    {
        /* 前の値が残る */
    }
    return item->ok;
}

/* 送る前の、カウンターの予約。残りが半分になったら次を予約する。失敗しても、今の予約の中なら送れる */
static bool ExpectReserve(uint8_t index)
{
    const char *name;
    uint64_t next;
    uint64_t left;
    bool ok;

    name = Bsw_Messages[index].name;
    ok = true;
    left = Now.reserved[index] - Now.counter[index];
    if (Now.counter[index] > LAST_COUNTER)
    {
        Fuzz_ExpectEvent("COUNTER_EXHAUSTED", name);
        ok = false;
    }
    else if (left <= HALF_RESERVE)
    {
        next = Now.counter[index] + COUNTER_RESERVE;
        ok = Fuzz_ExpectStore(index, next);
        if (ok == true)
        {
            Now.reserved[index] = next;
        }
        else if (left > 0U)
        {
            ok = true;
        }
        else
        {
            Fuzz_ExpectEvent("NVM_WRITE_FAILED", name);
        }
    }
    else
    {
        /* まだ足りる */
    }
    return ok;
}

static bool ExpectTx(Sending what)
{
    const Bsw_MessageConfig *message;
    const World *world;
    Item *item;
    SealInput with;

    message = &Bsw_Messages[what.index];
    world = Fuzz_GetWorld();
    item = Fuzz_AddExpected(ITEM_TX);
    Now.counter[what.index] = Now.counter[what.index] + 1U; /* 使い切っていないことは、予約で確かめた */
    item->id = message->canId;
    item->length = Fuzz_FrameLength(what.index);
    with.cipher = Fuzz_ModelKey(message->keyId);
    with.challenge = what.challenge;
    with.counter = Now.counter[what.index];
    with.index = what.index;
    Fuzz_Seal(with, what.payload, item->data);
    item->ok = Now.open && (world->fail.tx == false);
    if (item->ok == false)
    {
        Fuzz_ExpectEvent("TX_FAILED", message->name);
    }
    else
    {
        /* 送れた */
    }
    return item->ok;
}

bool Fuzz_ExpectSend(Sending what)
{
    bool ok;

    ok = ExpectReserve(what.index);
    if (ok == true)
    {
        ok = ExpectTx(what);
    }
    else
    {
        /* 送らない */
    }
    return ok;
}

bool Fuzz_IsIssued(uint8_t command)
{
    bool result;
    const ExchangeState *exchange;
    const World *world;

    world = Fuzz_GetWorld();
    exchange = &Now.exchange[command];
    result = exchange->issued && ((world->tick - exchange->issuedTick) < Bsw_Messages[command].timeoutTicks);
    return result;
}

bool Fuzz_IsWaiting(uint8_t command)
{
    bool result;
    const ExchangeState *exchange;
    const World *world;

    world = Fuzz_GetWorld();
    exchange = &Now.exchange[command];
    result =
        exchange->waiting && ((world->tick - exchange->waitingTick) < Bsw_Messages[command].timeoutTicks);
    return result;
}

void Fuzz_SawBoth(bool (*isActive)(uint8_t command), const char *name)
{
    const FuzzSetup *setup;
    uint8_t i;
    uint32_t active;
    bool on;
    bool given;

    given = (isActive != NULL) && (name != NULL);
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    active = 0U;
    for (i = 0U; i < setup->commandCount; i++)
    {
        on = isActive(setup->commands[i]);
        active = active + (uint32_t)on;
    }
    if (active > 1U)
    {
        Fuzz_Saw(name);
    }
    else
    {
        /* 1つだけか、ない */
    }
}

void Fuzz_ForgetExchanges(void)
{
    const FuzzSetup *setup;
    ExchangeState *exchange;
    uint8_t i;

    setup = Fuzz_GetSetup();
    for (i = 0U; i < setup->commandCount; i++)
    {
        exchange = &Now.exchange[setup->commands[i]];
        exchange->issued = false;
        exchange->waiting = false;
        exchange->arrived = false;
    }
}

bool Fuzz_IsUpdateValid(const uint8_t *payload)
{
    const FuzzSetup *setup;
    const uint8_t *key;
    int updateKeyDifference;
    int speedKeyDifference;
    bool result;
    bool given;

    given = (payload != NULL);
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    key = &payload[UPDATE_KEY_AT];
    updateKeyDifference = memcmp(key, setup->updateKey, CSM_KEY_LENGTH);
    speedKeyDifference = memcmp(key, setup->speedKey, CSM_KEY_LENGTH);
    result = Fuzz_IsZero(&payload[UPDATE_ZEROS_AT], UPDATE_ZEROS);
    result = result && (payload[0] == setup->unlockKeyId) && (updateKeyDifference != 0) &&
             (speedKeyDifference != 0);
    return result;
}

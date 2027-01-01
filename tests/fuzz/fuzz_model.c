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
#define AAD_FULL (14U)
#define DATA_ID_BITS (16U)
#define TEXT_BOTH_CHALLENGES_ACTIVE ("BOTH_CHALLENGES_ACTIVE")
#define TEXT_BOTH_WAITING ("BOTH_WAITING")
#define TEXT_COUNTER_EXHAUSTED ("COUNTER_EXHAUSTED")
#define TEXT_NVM_WRITE_FAILED ("NVM_WRITE_FAILED")
#define TEXT_TX_FAILED ("TX_FAILED")
#define ONLY_ONE (1U)
#define KEY_ID_AT (0U) /* 鍵の更新の中の、替える鍵の番号の位置 */

typedef struct
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[AAD_FULL];
    uint8_t spare[2]; /* 大きさを4の倍数にそろえる */
} AeadSpace;

static Csm_AeadInput PrepareAead(uint8_t index, uint64_t counter, const uint8_t *challenge);
static uint8_t ExpectReserve(uint8_t index);
static uint8_t ExpectTx(Sending what);

static Model Now;
static AeadSpace Space;

const Model *Fuzz_GetModel(void)
{
    const Model *place;

    place = &Now;
    return place;
}

Model *Fuzz_EditModel(void)
{
    Model *place;

    place = &Now;
    return place;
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

    if ((payload != NULL) && (frame != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    in = PrepareAead(with.index, with.counter, with.challenge);
    in.input = payload;
    out.data = &frame[COUNTER_BYTES];
    out.tag = &frame[COUNTER_BYTES + in.inputLength];
    Fuzz_PutNumber(frame, with.counter, COUNTER_BYTES);
    result = Crypto_Encrypt(with.cipher, in, out);
    if (result == E_OK)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
}

uint8_t Fuzz_Unseal(SealInput with, const uint8_t *frame, uint8_t *payload)
{
    Csm_AeadInput in;
    Std_ReturnType result;
    uint64_t counter;
    uint8_t opened;

    if ((payload != NULL) && (frame != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    counter = Fuzz_GetNumber(frame, COUNTER_BYTES);
    in = PrepareAead(with.index, counter, with.challenge);
    in.input = &frame[COUNTER_BYTES];
    in.tag = &frame[COUNTER_BYTES + in.inputLength];
    result = Crypto_Decrypt(with.cipher, in, payload);
    if (result == E_OK)
    {
        opened = TRUE;
    }
    else
    {
        opened = FALSE;
    }
    return opened;
}

void Fuzz_ExpectEvent(const char *event, const char *source)
{
    Item *item;

    if ((event != NULL) && (source != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    item = Fuzz_AddExpected(ITEM_EVENT);
    item->event = event;
    item->source = source;
    Fuzz_Saw(event);
}

uint8_t Fuzz_ExpectStore(uint8_t index, uint64_t value)
{
    const World *world;
    Item *item;

    world = Fuzz_GetWorld();
    item = Fuzz_AddExpected(ITEM_COUNTER);
    item->id = Bsw_Messages[index].dataId;
    item->value = value;
    item->length = 1U;
    if (world->fail.counter == FALSE)
    {
        item->ok = TRUE;
    }
    else
    {
        item->ok = FALSE;
    }
    if (item->ok == TRUE)
    {
        Now.stored[index] = value;
        Now.exists[index] = TRUE;
    }
    else
    {
        /* 前の値が残る */
    }
    return item->ok;
}

/* 送る前の、カウンターの予約。残りが半分になったら次を予約する。失敗しても、今の予約の中なら送れる */
static uint8_t ExpectReserve(uint8_t index)
{
    uint64_t next;
    uint64_t left;
    uint64_t last;
    uint32_t half;
    uint8_t ok;

    ok = TRUE;
    last = UINT64_MAX - COUNTER_RESERVE; /* これより大きければ、使い切った */
    half = COUNTER_RESERVE >> 1U;
    left = Now.reserved[index] - Now.counter[index];
    if (Now.counter[index] > last)
    {
        Fuzz_ExpectEvent(TEXT_COUNTER_EXHAUSTED, Bsw_Messages[index].name);
        ok = FALSE;
    }
    else if (left <= half)
    {
        next = Now.counter[index] + COUNTER_RESERVE;
        ok = Fuzz_ExpectStore(index, next);
        if (ok == TRUE)
        {
            Now.reserved[index] = next;
        }
        else if (left > NONE)
        {
            ok = TRUE;
        }
        else
        {
            Fuzz_ExpectEvent(TEXT_NVM_WRITE_FAILED, Bsw_Messages[index].name);
        }
    }
    else
    {
        /* まだ足りる */
    }
    return ok;
}

static uint8_t ExpectTx(Sending what)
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
    if ((Now.open == TRUE) && (world->fail.tx == FALSE))
    {
        item->ok = TRUE;
    }
    else
    {
        item->ok = FALSE;
    }
    if (item->ok == FALSE)
    {
        Fuzz_ExpectEvent(TEXT_TX_FAILED, message->name);
    }
    else
    {
        /* 送れた */
    }
    return item->ok;
}

uint8_t Fuzz_ExpectSend(Sending what)
{
    uint8_t ok;

    ok = ExpectReserve(what.index);
    if (ok == TRUE)
    {
        ok = ExpectTx(what);
    }
    else
    {
        /* 送らない */
    }
    return ok;
}

uint8_t Fuzz_IsIssued(uint8_t command)
{
    uint8_t result;
    const ExchangeState *exchange;
    const World *world;
    uint32_t age;

    world = Fuzz_GetWorld();
    exchange = &Now.exchange[command];
    age = world->tick - exchange->issuedTick;
    if ((exchange->issued == TRUE) && (age < Bsw_Messages[command].timeoutTicks))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

uint8_t Fuzz_IsWaiting(uint8_t command)
{
    uint8_t result;
    const ExchangeState *exchange;
    const World *world;
    uint32_t waited;

    world = Fuzz_GetWorld();
    exchange = &Now.exchange[command];
    waited = world->tick - exchange->waitingTick; /* 時計が一周しても、差は正しい */
    if ((exchange->waiting == TRUE) && (waited < Bsw_Messages[command].timeoutTicks))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

void Fuzz_SawBothIssued(void)
{
    const FuzzSetup *setup;
    uint8_t i;
    uint32_t active;
    uint8_t on;

    setup = Fuzz_GetSetup();
    active = 0U;
    for (i = 0U; i < setup->commandCount; i++)
    {
        on = Fuzz_IsIssued(setup->commands[i]);
        active = active + (uint32_t)on;
    }
    if (active > ONLY_ONE)
    {
        Fuzz_Saw(TEXT_BOTH_CHALLENGES_ACTIVE);
    }
    else
    {
        /* 1つだけか、ない */
    }
}

void Fuzz_SawBothWaiting(void)
{
    const FuzzSetup *setup;
    uint8_t i;
    uint32_t active;
    uint8_t on;

    setup = Fuzz_GetSetup();
    active = 0U;
    for (i = 0U; i < setup->commandCount; i++)
    {
        on = Fuzz_IsWaiting(setup->commands[i]);
        active = active + (uint32_t)on;
    }
    if (active > ONLY_ONE)
    {
        Fuzz_Saw(TEXT_BOTH_WAITING);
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
        exchange->issued = FALSE;
        exchange->waiting = FALSE;
        exchange->arrived = FALSE;
    }
}

uint8_t Fuzz_IsUpdateValid(const uint8_t *payload)
{
    const FuzzSetup *setup;
    const uint8_t *key;
    int updateKeyDifference;
    int speedKeyDifference;
    uint8_t result;

    if (payload != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    key = &payload[UPDATE_KEY_AT];
    updateKeyDifference = memcmp(key, setup->updateKey, CSM_KEY_LENGTH);
    speedKeyDifference = memcmp(key, setup->speedKey, CSM_KEY_LENGTH);
    result = Fuzz_IsZero(&payload[UPDATE_ZEROS_AT], UPDATE_ZEROS);
    if ((result == TRUE) && (payload[KEY_ID_AT] == setup->unlockKeyId) && (updateKeyDifference != SAME) &&
        (speedKeyDifference != SAME))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

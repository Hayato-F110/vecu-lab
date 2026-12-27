/* 模型：docs/standard/ の 01-architecture.md と 02-requirements.md から、1つの操作で起きるはずのことを
 * Fuzz_Expected に並べる。SecPdu.c とは別に書いた */
#include <stdlib.h>
#include <string.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Crypto.h"
#include "Csm_Types.h"
#include "KeyM.h"
#include "Std_Types.h"
#include "fuzz.h"

/* 暗号の入力の形（docs/standard/02-requirements.md）。
 * nonce：[data_id 2][0 が 2][カウンター 8]、AAD：[CAN ID 4][data_id 2][問い 8（あれば）] */
#define NONCE_COUNTER_AT (4U)
#define AAD_BASE (6U)
#define DATA_ID_BITS (16U)
/* SWC の値の範囲（config/system.yaml） */
#define SPEED_HIGHEST (250U)
#define SPEED_UNKNOWN (254U)
#define REQUEST_UNLOCK (1U) /* いちばん大きい値でもある */

Fuzz_ModelState Fuzz_Model;
Nonce Fuzz_Nonces[MAX_NONCES];
uint32_t Fuzz_NonceCount;

typedef struct
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[AAD_BASE + CHALLENGE_LENGTH];
    Csm_AeadInput in;
} Aead;

static void PrepareAead(Aead *aead, uint8_t index, uint64_t counter, const uint8_t *challenge)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[index];

    (void)memset(aead, 0, sizeof(*aead));
    Fuzz_PutNumber(aead->nonce, (uint64_t)message->dataId << DATA_ID_BITS, NONCE_COUNTER_AT);
    Fuzz_PutNumber(&aead->nonce[NONCE_COUNTER_AT], counter, COUNTER_BYTES);
    Fuzz_PutNumber(aead->aad, ((uint64_t)message->canId << DATA_ID_BITS) | message->dataId, AAD_BASE);
    aead->in.nonce = aead->nonce;
    aead->in.aad = aead->aad;
    aead->in.aadLength = AAD_BASE;
    aead->in.inputLength = message->payloadLength;
    if (challenge != NULL)
    {
        (void)memcpy(&aead->aad[AAD_BASE], challenge, CHALLENGE_LENGTH);
        aead->in.aadLength += CHALLENGE_LENGTH;
    }
}

void Fuzz_Seal(uint8_t index, const uint8_t *key, uint64_t counter, const uint8_t *challenge,
               const uint8_t *payload, uint8_t *frame)
{
    const uint8_t length = Bsw_Messages[index].payloadLength;
    const Csm_AeadOutput out = {.data = &frame[COUNTER_BYTES], .tag = &frame[COUNTER_BYTES + length]};
    Aead aead;

    PrepareAead(&aead, index, counter, challenge);
    aead.in.input = payload;
    Fuzz_PutNumber(frame, counter, COUNTER_BYTES);
    if (Crypto_Encrypt(key, aead.in, out) != E_OK)
    {
        abort(); /* 試験の側の誤り */
    }
}

bool Fuzz_Unseal(uint8_t index, const uint8_t *key, const uint8_t *challenge, const uint8_t *frame,
                 uint8_t *payload)
{
    const uint8_t length = Bsw_Messages[index].payloadLength;
    Aead aead;

    PrepareAead(&aead, index, Fuzz_GetNumber(frame, COUNTER_BYTES), challenge);
    aead.in.input = &frame[COUNTER_BYTES];
    aead.in.tag = &frame[COUNTER_BYTES + length];
    return Crypto_Decrypt(key, aead.in, payload) == E_OK;
}

void Fuzz_ExpectEvent(const char *event, const char *source)
{
    Item *const item = Fuzz_Add(&Fuzz_Expected, ITEM_EVENT);

    item->event = event;
    item->source = source;
    Fuzz_Saw(event);
}

/* 起動のとき（その場で終わる保存）。失敗したときの記録は、頼んだ側ごとに違うので、ここでは並べない */
bool Fuzz_ExpectStore(uint8_t index, uint64_t value)
{
    Item *const item = Fuzz_Add(&Fuzz_Expected, ITEM_COUNTER);

    item->id = Bsw_Messages[index].dataId;
    item->value = value;
    item->length = 1U;
    item->ok = !Fuzz_FailCounter;
    if (item->ok)
    {
        Fuzz_Model.stored[index] = value;
        Fuzz_Model.exists[index] = true;
    }
    return item->ok;
}

bool Fuzz_ExpectSend(uint8_t index, const uint8_t *payload, const uint8_t *challenge)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[index];
    bool ok = true;

    if (Fuzz_Model.counter[index] > (UINT64_MAX - COUNTER_RESERVE))
    {
        Fuzz_ExpectEvent("COUNTER_EXHAUSTED", message->name);
        ok = false;
    }
    else
    {
        /* 残りが半分になったら、次を予約する。失敗しても、今の予約の中なら送れる */
        if (((Fuzz_Model.reserved[index] - Fuzz_Model.counter[index]) <= (COUNTER_RESERVE / 2U)) &&
            Fuzz_ExpectStore(index, Fuzz_Model.counter[index] + COUNTER_RESERVE))
        {
            Fuzz_Model.reserved[index] = Fuzz_Model.counter[index] + COUNTER_RESERVE;
        }
        if (Fuzz_Model.counter[index] >= Fuzz_Model.reserved[index])
        {
            Fuzz_ExpectEvent("NVM_WRITE_FAILED", message->name);
            ok = false;
        }
    }
    if (ok)
    {
        Item *const item = Fuzz_Add(&Fuzz_Expected, ITEM_TX);

        Fuzz_Model.counter[index]++;
        item->id = message->canId;
        item->length = (uint8_t)(COUNTER_BYTES + message->payloadLength + TAG_BYTES);
        Fuzz_Seal(index, Fuzz_ModelKey(message->keyId), Fuzz_Model.counter[index], challenge, payload,
                  item->data);
        item->ok = Fuzz_Model.open && (!Fuzz_FailTx);
        ok = item->ok;
        if (!ok)
        {
            Fuzz_ExpectEvent("TX_FAILED", message->name);
        }
    }
    return ok;
}

bool Fuzz_IsIssued(uint8_t command)
{
    const Exchange *const exchange = &Fuzz_Model.exchange[command];

    return exchange->issued && ((Fuzz_Tick - exchange->issuedTick) < Bsw_Messages[command].timeoutTicks);
}

bool Fuzz_IsWaiting(uint8_t command)
{
    const Exchange *const exchange = &Fuzz_Model.exchange[command];

    return exchange->waiting && ((Fuzz_Tick - exchange->waitingTick) < Bsw_Messages[command].timeoutTicks);
}

/* 2つの組が同時に生きている場面まで届いたか（組の取り違えは、ここでしか見つからない） */
void Fuzz_SawBoth(bool (*isActive)(uint8_t command), const char *name)
{
    uint32_t active = 0U;

    for (uint8_t i = 0U; i < Fuzz_CommandCount; i++)
    {
        active += isActive(Fuzz_Commands[i]) ? 1U : 0U;
    }
    if (active > 1U)
    {
        Fuzz_Saw(name);
    }
}

Pending Fuzz_Queue[BSW_MAX_MESSAGES];
uint32_t Fuzz_QueueCount;

Pending *Fuzz_FindPending(uint8_t index)
{
    Pending *found = NULL;

    for (uint32_t i = 0U; i < Fuzz_QueueCount; i++)
    {
        if (Fuzz_Queue[i].judged.index == index)
        {
            found = &Fuzz_Queue[i];
        }
    }
    return found;
}

/* 新しいフレームは、これより大きい番号でなければならない（SWR-012） */
uint64_t Fuzz_LastCounter(uint8_t index)
{
    const Pending *const pending = Fuzz_FindPending(index);

    return (pending != NULL) ? pending->highest : Fuzz_Model.counter[index];
}

Judgement Fuzz_Judge(const Incoming *incoming)
{
    const struct canfd_frame *const frame = &incoming->frame;
    Judgement judged = {.verdict = REJECT_SILENT, .index = BSW_MAX_MESSAGES};

    if ((incoming->size == (ssize_t)CANFD_MTU) && (frame->len <= CANFD_MAX_DLEN))
    {
        judged.index = Fuzz_IndexOfCanId(frame->can_id, false);
    }
    if (judged.index < BSW_MAX_MESSAGES)
    {
        const Bsw_MessageConfig *const message = &Bsw_Messages[judged.index];
        const bool isCommand = (message->role == BSW_ROLE_COMMAND);

        judged.counter = Fuzz_GetNumber(frame->data, COUNTER_BYTES);
        if (frame->len != (COUNTER_BYTES + message->payloadLength + TAG_BYTES))
        {
            judged.verdict = REJECT_LENGTH;
        }
        else if (judged.counter <= Fuzz_LastCounter(judged.index))
        {
            judged.verdict = REJECT_FRESHNESS;
        }
        else if (isCommand && !Fuzz_IsIssued(judged.index))
        {
            judged.verdict = REJECT_CHALLENGE;
        }
        else if (!Fuzz_Unseal(judged.index, Fuzz_ModelKey(message->keyId),
                              isCommand ? Fuzz_Model.exchange[judged.index].issuedValue : NULL, frame->data,
                              judged.payload))
        {
            judged.verdict = REJECT_AUTH;
        }
        else
        {
            judged.verdict = ACCEPT;
        }
    }
    return judged;
}

bool Fuzz_IsUpdateValid(const uint8_t *payload)
{
    return (payload[0] == Fuzz_UnlockKeyId) && Fuzz_IsZero(&payload[UPDATE_ZEROS_AT], UPDATE_ZEROS) &&
           (memcmp(&payload[UPDATE_KEY_AT], Fuzz_UpdateKey, CSM_KEY_LENGTH) != 0) &&
           (memcmp(&payload[UPDATE_KEY_AT], Fuzz_SpeedKey, CSM_KEY_LENGTH) != 0);
}

/* 開始の合図：新しい問いを作って送る */
static void ExpectIssue(const Bsw_MessageConfig *message, Exchange *exchange)
{
    exchange->issued = false;
    uint8_t value[CHALLENGE_LENGTH] = {0};

    if (!Fuzz_FailRandom)
    {
        Fuzz_Model.randomCalls++;
        Fuzz_Derive(value, CHALLENGE_LENGTH, KIND_RANDOM, Fuzz_Model.randomCalls);
    }
    if (Fuzz_FailRandom)
    {
        Fuzz_ExpectEvent("RANDOM_FAILED", Bsw_Messages[message->challengeIndex].name);
    }
    else if (Fuzz_ExpectSend(message->challengeIndex, value, NULL))
    {
        (void)memcpy(exchange->previousValue, exchange->issuedValue, CHALLENGE_LENGTH);
        (void)memcpy(exchange->issuedValue, value, CHALLENGE_LENGTH);
        exchange->issuedTick = Fuzz_Tick;
        exchange->issued = true;
        Fuzz_Saw("CHALLENGE_SENT");
        Fuzz_SawBoth(Fuzz_IsIssued, "BOTH_CHALLENGES_ACTIVE");
    }
    else
    {
        /* 送れなかった問いは使わない */
    }
}

/* 問い：待っている操作があれば、答えて送る */
static void ExpectAnswer(const Bsw_MessageConfig *message, const Judgement *judged, uint8_t command)
{
    Exchange *const exchange = &Fuzz_Model.exchange[command % BSW_MAX_MESSAGES];

    if (exchange->waiting && exchange->arrived)
    {
        exchange->waiting = false;
        exchange->arrived = false;
        if (Fuzz_ExpectSend(command, exchange->waitingPayload, judged->payload))
        {
            Fuzz_Saw(Fuzz_IsSpeed(command) ? "SPEED_SENT" : "COMMAND_SENT");
        }
    }
    else
    {
        Fuzz_ExpectEvent("CHALLENGE_UNEXPECTED", message->name);
    }
}

/* 鍵を替えたあと：前の鍵で守ったものを捨て、返事を送る */
static void ExpectKeyReplaced(const Bsw_MessageConfig *message, const Judgement *judged)
{
    uint8_t status[KEYM_STATUS_LENGTH];

    (void)memcpy(Fuzz_Model.previousKey, Fuzz_Model.unlockKey, CSM_KEY_LENGTH);
    (void)memcpy(Fuzz_Model.unlockKey, &judged->payload[UPDATE_KEY_AT], CSM_KEY_LENGTH);
    Fuzz_Model.keyChanges++;
    for (uint8_t i = 0U; i < Fuzz_CommandCount; i++)
    {
        /* 前の鍵のときの問いと待ちは捨てる。車速の組も、いっしょに捨てる */
        Fuzz_Model.exchange[Fuzz_Commands[i]].issued = false;
        Fuzz_Model.exchange[Fuzz_Commands[i]].waiting = false;
        Fuzz_Model.exchange[Fuzz_Commands[i]].arrived = false;
    }
    for (uint32_t i = 0U; i < Fuzz_QueueCount; i++)
    {
        /* 前の鍵で守ったフレームは渡さない（SWR-033） */
        Fuzz_Queue[i].keyReplaced =
            Fuzz_Queue[i].keyReplaced || (Bsw_Messages[Fuzz_Queue[i].judged.index].keyId == Fuzz_UnlockKeyId);
    }
    Fuzz_ExpectEvent("KEY_UPDATED", message->name);
    Fuzz_PutNumber(status, judged->counter, KEYM_STATUS_LENGTH);
    if (Fuzz_ExpectSend(message->statusIndex, status, NULL))
    {
        Fuzz_Saw("STATUS_SENT");
    }
}

static void ExpectKeyStore(const Bsw_MessageConfig *message, const Judgement *judged)
{
    Item *const item = Fuzz_Add(&Fuzz_Expected, ITEM_KEY);

    item->id = Fuzz_UnlockKeyId;
    item->ok = !Fuzz_FailKey;
    item->length = CSM_KEY_LENGTH;
    (void)memcpy(item->data, &judged->payload[UPDATE_KEY_AT], CSM_KEY_LENGTH);
    if (Fuzz_FailKey)
    {
        Fuzz_ExpectEvent("KEY_STORE_FAILED", message->name);
    }
    else
    {
        ExpectKeyReplaced(message, judged);
    }
}

/* SWC への受け渡し。値の範囲は、生成した RTE が確かめる。範囲の中なら true */
static bool ExpectRte(const Bsw_MessageConfig *message, const Judgement *judged)
{
    bool valid;
    Item *const item = Fuzz_Add(&Fuzz_Expected, ITEM_RTE);

    item->id = judged->index;
    item->length = message->payloadLength;
    (void)memcpy(item->data, judged->payload, item->length);
    if (Fuzz_IsSpeed(judged->index))
    {
        /* VehicleSpeed：0〜250 km/h と、分からない（254） */
        valid = (judged->payload[0] <= SPEED_HIGHEST) || (judged->payload[0] == SPEED_UNKNOWN);
        Fuzz_Saw(valid ? "SPEED_DELIVERED" : "SPEED_OUT_OF_RANGE");
    }
    else
    {
        valid = (judged->payload[0] <= REQUEST_UNLOCK); /* KeyRequest：NONE か UNLOCK */
        if (valid && (judged->payload[0] == REQUEST_UNLOCK))
        {
            Fuzz_Saw("UNLOCK_DELIVERED");
        }
    }
    return valid;
}

/* 中身の正しい鍵の更新 */
static void ExpectUpdate(const Bsw_MessageConfig *message, const Judgement *judged, uint8_t motion)
{
    if (motion == BSWM_MOTION_MOVING)
    {
        Fuzz_ExpectEvent("KEY_UPDATE_DENIED_MOVING", message->name);
    }
    else if (motion != BSWM_MOTION_STOPPED)
    {
        Fuzz_ExpectEvent("KEY_UPDATE_DENIED_SPEED_UNKNOWN", message->name);
    }
    else
    {
        ExpectKeyStore(message, judged);
    }
}

static void ExpectDelivery(const Pending *pending)
{
    const Judgement *const judged = &pending->judged;
    const Bsw_MessageConfig *const message = &Bsw_Messages[judged->index];
    const uint8_t command = Fuzz_CommandOf(judged->index);
    bool valid = true;

    if (message->role == BSW_ROLE_START)
    {
        valid = Fuzz_IsZero(judged->payload, message->payloadLength);
        if (valid)
        {
            ExpectIssue(message, &Fuzz_Model.exchange[command % BSW_MAX_MESSAGES]);
        }
    }
    else if (message->role == BSW_ROLE_CHALLENGE)
    {
        ExpectAnswer(message, judged, command);
    }
    else if (message->role == BSW_ROLE_KEY_UPDATE)
    {
        valid = Fuzz_IsUpdateValid(judged->payload);
        if (valid)
        {
            /* 届いた時点と渡す時点の、両方とも停車中でなければ断る（SWR-036） */
            ExpectUpdate(message, judged,
                         (pending->motion == BSWM_MOTION_STOPPED) ? Fuzz_Model.motion : pending->motion);
        }
    }
    else
    {
        valid = ExpectRte(message, judged);
    }
    if (!valid)
    {
        Fuzz_ExpectEvent("PAYLOAD_INVALID", message->name);
    }
}

static bool IsForSwc(uint8_t index)
{
    const Bsw_MessageRole role = Bsw_Messages[index].role;

    return (role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND);
}

void Fuzz_SettlePending(const Pending *pending)
{
    if (!pending->fails)
    {
        Fuzz_Model.stored[pending->judged.index] = pending->judged.counter;
        Fuzz_Model.exists[pending->judged.index] = true;
    }
}

/* 番号の保存を頼み、列の最後に並べる */
static void ExpectHold(const Judgement *judged, bool dropped)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[judged->index];
    Pending *const pending = &Fuzz_Queue[Fuzz_QueueCount];
    Item *const item = Fuzz_Add(&Fuzz_Expected, ITEM_COUNTER);

    Fuzz_QueueCount++;
    (void)memset(pending, 0, sizeof(*pending));
    pending->judged = *judged;
    pending->highest = judged->counter;
    pending->tick = Fuzz_Tick;
    pending->left = Fuzz_SaveDelay[judged->index];
    pending->fails = Fuzz_SaveFails[judged->index] || Fuzz_FailCounter;
    pending->motion = Fuzz_Model.motion;
    pending->dropped = dropped;
    item->id = message->dataId;
    item->value = judged->counter;
    item->length = (message->role == BSW_ROLE_KEY_UPDATE) ? 1U : 0U; /* SWR-013 */
    if (pending->left == 0U)
    {
        Fuzz_SettlePending(pending);
    }
}

static void ExpectDiscard(uint8_t index, const char *reason)
{
    Fuzz_ExpectEvent(reason, Bsw_Messages[index].name);
    if (Bsw_Messages[index].role == BSW_ROLE_CHALLENGE)
    {
        Fuzz_Model.exchange[Fuzz_CommandOf(index)].arrived = false; /* 待ち時間が過ぎたら、時間切れになる */
    }
}

/* 新しい値を渡せなかった。SWC が使うものなら、前の値を「分からない」にさせる */
static void ExpectLost(uint8_t index)
{
    if (IsForSwc(index))
    {
        Item *const item = Fuzz_Add(&Fuzz_Expected, ITEM_LOST);

        item->id = index;
        if (Fuzz_IsSpeed(index))
        {
            Fuzz_Saw("SPEED_LOST");
        }
    }
}

/* 列の先頭の保存が終わった */
static void ExpectFinish(const Pending *pending)
{
    const uint8_t index = pending->judged.index;
    const bool newer = pending->highest > pending->judged.counter;
    bool lost = newer; /* 新しい値があったのに、渡せなかった */

    if (pending->fails)
    {
        ExpectDiscard(index, "NVM_WRITE_FAILED");
        if (pending->dropped)
        {
            Fuzz_Model.counter[index] = pending->judged.counter; /* 動いている間は断る */
        }
    }
    else
    {
        Fuzz_Model.counter[index] = pending->judged.counter;
        if (pending->dropped)
        {
            Fuzz_Saw("DROPPED_COUNTER_SAVED");
        }
        else if (pending->keyReplaced)
        {
            ExpectDiscard(index, "KEY_REPLACED");
        }
        else if ((Fuzz_Tick - pending->tick) >= HOLD_CYCLES)
        {
            ExpectDiscard(index, "NVM_LATE");
            lost = true;
        }
        else
        {
            if (pending->tick != Fuzz_Tick)
            {
                Fuzz_Saw("DELIVERED_AFTER_WAIT");
            }
            ExpectDelivery(pending);
        }
    }
    if (lost)
    {
        ExpectLost(index);
    }
    if (newer)
    {
        Judgement number = {.verdict = ACCEPT, .index = index, .counter = pending->highest};

        ExpectHold(&number, true);
    }
}

/* 保存が終わった分を、届いた順に片付ける。先頭が終わっていなければ、後ろも待つ */
void Fuzz_ExpectDrain(void)
{
    bool ready = true;

    while ((Fuzz_QueueCount > 0U) && ready)
    {
        const Pending first = Fuzz_Queue[0];
        const bool isUpdate = (Bsw_Messages[first.judged.index].role == BSW_ROLE_KEY_UPDATE);

        ready = (first.left == 0U);
        if (ready && isUpdate && Fuzz_Model.hasWaited && (Fuzz_Model.waitedTick == Fuzz_Tick))
        {
            ready = false;
            Fuzz_Saw("UPDATE_WAITED_FOR_SPEED");
        }
        if (ready)
        {
            Fuzz_QueueCount--;
            (void)memmove(&Fuzz_Queue[0], &Fuzz_Queue[1], Fuzz_QueueCount * sizeof(Fuzz_Queue[0]));
            ExpectFinish(&first);
            if (IsForSwc(first.judged.index) && (first.tick != Fuzz_Tick))
            {
                Fuzz_Model.hasWaited = true;
                Fuzz_Model.waitedTick = Fuzz_Tick;
            }
        }
    }
}

struct canfd_frame Fuzz_Accepted[SLOTS];
uint32_t Fuzz_AcceptedCount;

/* 断られた理由が、鍵が前のものだったことだけか（前の鍵でなら、開封できるか） */
static bool IsOnlyKeyOld(uint8_t index, const uint8_t *frame)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[index];
    const uint8_t *const challenge =
        (message->role == BSW_ROLE_COMMAND) ? Fuzz_Model.exchange[index].issuedValue : NULL;
    uint8_t payload[BSW_MAX_PAYLOAD];

    return (message->keyId == Fuzz_UnlockKeyId) && (Fuzz_Model.keyChanges > 0U) &&
           Fuzz_Unseal(index, Fuzz_Model.previousKey, challenge, frame, payload);
}

/* 認証に通ったフレームが届いた。前の分の保存を待っていれば、番号だけを覚えて捨てる */
static void ExpectArrival(const Judgement *judged)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[judged->index];
    Pending *const pending = Fuzz_FindPending(judged->index);

    if (pending != NULL)
    {
        if (!pending->busyReported)
        {
            Fuzz_ExpectEvent("NVM_BUSY", message->name);
        }
        pending->busyReported = true;
        pending->highest = judged->counter;
    }
    else
    {
        if (message->role == BSW_ROLE_CHALLENGE)
        {
            const uint8_t command = Fuzz_CommandOf(judged->index);

            Fuzz_Model.exchange[command].arrived =
                Fuzz_IsWaiting(command); /* 時間は、届いた時点で見る（SWR-022） */
        }
        ExpectHold(judged, false);
        Fuzz_ExpectDrain();
    }
}

static void ExpectAccepted(const Bsw_MessageConfig *message, const Incoming *incoming,
                           const Judgement *judged)
{
    if (message->role == BSW_ROLE_COMMAND)
    {
        Fuzz_Model.exchange[judged->index].issued = false; /* 認証に通った要求1回で使い終わる */
    }
    Fuzz_Accepted[Fuzz_AcceptedCount % SLOTS] = incoming->frame;
    Fuzz_AcceptedCount++;
    if ((message->keyId == Fuzz_UnlockKeyId) && (Fuzz_Model.keyChanges > 0U))
    {
        Fuzz_Saw("NEW_KEY_ACCEPTED");
    }
    ExpectArrival(judged);
}

/* 攻撃の形のフレームを断った場面まで届いたか */
static void SawAttackRejected(const Bsw_MessageConfig *message, const Incoming *incoming,
                              const Judgement *judged)
{
    if ((judged->verdict != ACCEPT) && (incoming->origin == FROM_REPLAY))
    {
        Fuzz_Saw("REPLAY_REJECTED");
    }
    /* カウンターは新しいのに、問いで断られたものだけを数える（止めておく攻撃。TS-006） */
    if (((judged->verdict == REJECT_CHALLENGE) || (judged->verdict == REJECT_AUTH)) && incoming->wasValid &&
        (message->role == BSW_ROLE_COMMAND))
    {
        Fuzz_Saw(Fuzz_IsSpeed(judged->index) ? "STASHED_SPEED_REJECTED" : "STASHED_UNLOCK_REJECTED");
    }
}

void Fuzz_ExpectFrame(const Incoming *incoming, const Judgement *judged)
{
    if (judged->index < BSW_MAX_MESSAGES)
    {
        const Bsw_MessageConfig *const message = &Bsw_Messages[judged->index];

        switch (judged->verdict)
        {
            case REJECT_LENGTH:
                Fuzz_ExpectEvent("LENGTH_INVALID", message->name);
                break;
            case REJECT_FRESHNESS:
                Fuzz_ExpectEvent("FRESHNESS_FAILED", message->name);
                break;
            case REJECT_CHALLENGE:
                Fuzz_ExpectEvent("CHALLENGE_MISSING", message->name);
                break;
            case REJECT_AUTH:
                Fuzz_ExpectEvent("AUTH_FAILED", message->name);
                if (incoming->choseOldKey && IsOnlyKeyOld(judged->index, incoming->frame.data))
                {
                    Fuzz_Saw("OLD_KEY_REJECTED");
                }
                break;
            case ACCEPT:
                ExpectAccepted(message, incoming, judged);
                break;
            case REJECT_SILENT:
            default:
                break;
        }
        SawAttackRejected(message, incoming, judged);
    }
}

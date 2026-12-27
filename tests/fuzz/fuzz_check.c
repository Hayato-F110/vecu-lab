/* 照らし合わせ：起きたことが、決まり F-1〜F-8（docs/test-plans/DTE-15.md）に反していないか */
#include <string.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "NvM.h"
#include "fuzz.h"
#include "fuzz_swc.h"

FactList Fuzz_Speeds;
FactList Fuzz_Unlocks;
FactList Fuzz_Updates;
uint32_t Fuzz_ArrivalOrder;

/* 送ったフレームの決まり。模型を進めたあとに呼ぶ（返事は、替えたあとの鍵で作るため） */
static void CheckSentCounters(void)
{
    for (uint32_t i = 0U; (i < Fuzz_Actual.count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &Fuzz_Actual.items[i];

        if (item->kind == ITEM_TX)
        {
            const uint8_t index = Fuzz_IndexOfCanId(item->id, true);
            const uint64_t counter = Fuzz_GetNumber(item->data, COUNTER_BYTES);
            const uint8_t *key;

            if (index >= BSW_MAX_MESSAGES)
            {
                Fuzz_Violation("F-7", "送るはずのない CAN ID");
                break;
            }
            key = Fuzz_ModelKey(Bsw_Messages[index].keyId);
            if (counter > item->stored)
            {
                Fuzz_Violation("F-3", "保存していないカウンターで送った");
            }
            for (uint32_t n = 0U; n < Fuzz_NonceCount; n++)
            {
                if ((Fuzz_Nonces[n].dataId == Bsw_Messages[index].dataId) &&
                    (Fuzz_Nonces[n].counter == counter) &&
                    (memcmp(Fuzz_Nonces[n].key, key, CSM_KEY_LENGTH) == 0))
                {
                    Fuzz_Violation("F-3", "同じ鍵と nonce の組を2度使った");
                }
            }
            if (Fuzz_NonceCount < MAX_NONCES)
            {
                (void)memcpy(Fuzz_Nonces[Fuzz_NonceCount].key, key, CSM_KEY_LENGTH);
                Fuzz_Nonces[Fuzz_NonceCount].dataId = Bsw_Messages[index].dataId;
                Fuzz_Nonces[Fuzz_NonceCount].counter = counter;
                Fuzz_NonceCount++;
            }
        }
    }
}

void Fuzz_AddFact(FactList *list, const Judgement *judged, bool failed)
{
    if (list->count < (sizeof(list->items) / sizeof(list->items[0])))
    {
        list->items[list->count] = (Fact){.counter = judged->counter,
                                          .order = Fuzz_ArrivalOrder,
                                          .tick = Fuzz_Tick,
                                          .value = judged->payload[0],
                                          .failed = failed};
        list->count++;
    }
}

void Fuzz_RecordArrival(const Judgement *judged)
{
    if (judged->verdict == ACCEPT)
    {
        const Save *const save = &Fuzz_Saves[judged->index];

        Fuzz_ArrivalOrder++;
        if (Fuzz_IsSpeed(judged->index))
        {
            Fuzz_AddFact(&Fuzz_Speeds, judged,
                         save->own && (save->value == judged->counter) && (save->status == NVM_FAILED));
        }
        else if (Bsw_Messages[judged->index].role == BSW_ROLE_COMMAND)
        {
            Fuzz_AddFact(&Fuzz_Unlocks, judged, false);
        }
        else if (judged->index == Fuzz_UpdateIndex)
        {
            Fuzz_AddFact(&Fuzz_Updates, judged, false);
        }
        else
        {
            /* 車速・解錠・鍵の更新のほかは見ない */
        }
    }
}

/* 番号が counter の要求（なければ、最後に届いた要求）より先に届いた、最新の車速が停車中か。
 * 鍵の更新では、この周期に届いた車速を数えない（SWR-036）。
 * 解錠では、あとに届いて、もう SWC に渡った車速も数える（同じ周期なら新しい車速で決める。SWR-043） */
bool Fuzz_WasStoppedBefore(const FactList *targets, uint64_t counter)
{
    const bool isUpdate = (targets == &Fuzz_Updates);
    const Fact *latest = NULL;
    uint32_t order = Fuzz_ArrivalOrder;

    for (uint32_t i = 0U; i < targets->count; i++)
    {
        if (targets->items[i].counter == counter)
        {
            order = targets->items[i].order;
        }
    }
    for (uint32_t i = 0U; i < Fuzz_Speeds.count; i++)
    {
        const Fact *const speed = &Fuzz_Speeds.items[i];
        const bool counted = isUpdate ? ((speed->order < order) && (speed->tick != Fuzz_Tick))
                                      : ((speed->order < order) || (speed->counter <= Fuzz_LastSpeed));

        /* 保存に失敗した車速では、値を変えない（SWR-042） */
        if (counted && !speed->failed)
        {
            latest = speed;
        }
    }
    return (latest != NULL) && (latest->value < MOVING_SPEED) &&
           ((Fuzz_Tick - latest->tick) < (HOLD_CYCLES + SPEED_CYCLES));
}

/* 本物が渡してよいフレーム：保存待ちの列にあるか、いま届いて認証に通ったもの。なければ NULL */
static const Pending *FindDeliverable(const Judgement *judged, uint8_t index)
{
    static Pending arriving;
    const Pending *found = Fuzz_FindPending(index);

    if ((found == NULL) && (judged != NULL) && (judged->verdict == ACCEPT) && (judged->index == index))
    {
        arriving = (Pending){.judged = *judged, .motion = Fuzz_Model.motion};
        found = &arriving;
    }
    return ((found != NULL) && !found->dropped) ? found : NULL;
}

/* 待っている操作への問いか。届いた時点で決めたものは、保存を待つ間も使える */
static bool IsAnswerable(uint8_t command, const Pending *challenge)
{
    return (challenge != NULL) &&
           ((Fuzz_FindPending(challenge->judged.index) != NULL)
                ? (Fuzz_Model.exchange[command].waiting && Fuzz_Model.exchange[command].arrived)
                : Fuzz_IsWaiting(command));
}

/* F-2・F-3：渡した中身には、認証に通り、番号を保存したフレームがある */
static void CheckSource(const Judgement *judged, const Item *item)
{
    const uint8_t from = (item->kind == ITEM_RTE) ? (uint8_t)item->id : Fuzz_UpdateIndex;
    const Pending *const source = FindDeliverable(judged, from);

    if (source == NULL)
    {
        Fuzz_Violation("F-2", "渡してよいフレームがないのに、中身を渡した");
    }
    else if (item->stored != source->judged.counter)
    {
        Fuzz_Violation("F-3", "カウンターを保存する前に、中身を渡した");
    }
    else
    {
        /* 決まりどおり */
    }
}

/* F-5：要求を送ったのは、頼んだ問いに答えたときだけ */
static void CheckAnswer(const Judgement *judged, const Item *item, uint8_t sent)
{
    const Pending *const challenge = FindDeliverable(judged, Bsw_Messages[sent].challengeIndex);
    uint8_t payload[BSW_MAX_PAYLOAD];

    if (!IsAnswerable(sent, challenge))
    {
        Fuzz_Violation("F-5", "頼んでいない・期限の切れた・使い終わった問いに答えた");
    }
    else if (!Fuzz_Unseal(sent, Fuzz_ModelKey(Bsw_Messages[sent].keyId), challenge->judged.payload,
                          item->data, payload))
    {
        Fuzz_Violation("F-5", "届いた問いと違う値で答えた");
    }
    else
    {
        /* 決まりどおり */
    }
}

/* F-6・F-8：保存した鍵は、停車中に届いた更新の中身と同じ */
static void CheckKeyStore(bool hasUpdate, const Pending *update, const Item *item)
{
    if (!(hasUpdate && Fuzz_IsUpdateValid(update->judged.payload) && (item->id == Fuzz_UnlockKeyId) &&
          (memcmp(item->data, &update->judged.payload[UPDATE_KEY_AT], CSM_KEY_LENGTH) == 0)))
    {
        Fuzz_Violation("F-6", "決まりと違う中身で、鍵を保存しようとした");
    }
    if ((Fuzz_Model.motion != BSWM_MOTION_STOPPED) || (update->motion != BSWM_MOTION_STOPPED))
    {
        Fuzz_Violation("F-6", "停車中でないのに、鍵を保存しようとした");
    }
    if (Fuzz_UseSwc && !Fuzz_WasStoppedBefore(&Fuzz_Updates, item->stored))
    {
        Fuzz_Violation("F-8", "先に届いた車速が停車中でないのに、鍵を保存しようとした");
    }
}

/* F-4：使える問いがないのに、要求が SWC に届いていないか */
static void CheckIssued(void)
{
    for (uint32_t i = 0U; (i < Fuzz_Actual.count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &Fuzz_Actual.items[i];

        if ((item->kind == ITEM_RTE) && !Fuzz_IsIssued((uint8_t)item->id) &&
            (Fuzz_FindPending((uint8_t)item->id) == NULL))
        {
            Fuzz_Violation("F-4", "使える問いがないのに、要求が SWC に届いた");
        }
    }
}

/* F-5・F-6：送ったのが、要求なら問いへの答えか、鍵の更新の返事なら鍵を保存したあとか */
static void CheckSending(const Judgement *judged, const Item *item, bool keyStored)
{
    const uint8_t sent = Fuzz_IndexOfCanId(item->id, true);

    if ((sent < BSW_MAX_MESSAGES) && (Bsw_Messages[sent].role == BSW_ROLE_COMMAND))
    {
        CheckAnswer(judged, item, sent);
    }
    if ((item->id == Bsw_Messages[Bsw_Messages[Fuzz_UpdateIndex].statusIndex].canId) && !keyStored)
    {
        Fuzz_Violation("F-6", "鍵を保存していないのに、返事をした");
    }
}

/* 模型を進める前に見る決まり。judged がなければ、フレーム以外の操作 */
void Fuzz_CheckBefore(const Judgement *judged)
{
    const bool rejected = (judged != NULL) && (judged->verdict != ACCEPT);
    const Pending *const update = FindDeliverable(judged, Fuzz_UpdateIndex);
    /* FindDeliverable は同じ置き場を使い回すので、更新の中身は写しておく */
    const Pending updateCopy = (update != NULL) ? *update : (Pending){0};
    bool keyStored = false;

    /* F-4 を先に見る。問いのない要求が届くと F-2 も破れるので、あとに見ると F-2 とだけ出る */
    CheckIssued();
    for (uint32_t i = 0U; (i < Fuzz_Actual.count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &Fuzz_Actual.items[i];

        if (rejected && (item->kind != ITEM_EVENT))
        {
            Fuzz_Violation("F-2", "断るべきフレームで、保存・受け渡し・送信が起きた");
        }
        switch (item->kind)
        {
            case ITEM_COUNTER:
                if (item->value < item->stored)
                {
                    Fuzz_Violation("F-3", "保存するカウンターが減った");
                }
                break;
            case ITEM_RTE:
                CheckSource(judged, item);
                break;
            case ITEM_KEY:
                CheckSource(judged, item);
                CheckKeyStore(update != NULL, &updateCopy, item);
                keyStored = item->ok;
                break;
            case ITEM_TX:
                CheckSending(judged, item, keyStored);
                break;
            case ITEM_EVENT:
            case ITEM_LOST:
            default:
                break;
        }
    }
}

static bool IsSame(const Item *a, const Item *b)
{
    return (a->kind == b->kind) && (a->ok == b->ok) && (strcmp(a->event, b->event) == 0) &&
           (strcmp(a->source, b->source) == 0) && (a->id == b->id) && (a->value == b->value) &&
           (a->length == b->length) && (memcmp(a->data, b->data, sizeof(a->data)) == 0);
}

static void Mix(const void *data, size_t length)
{
    const uint8_t *const bytes = data;

    for (size_t i = 0U; i < length; i++)
    {
        Fuzz_InputDigest = Fuzz_Mix(Fuzz_InputDigest, bytes[i]);
    }
}

void Fuzz_CheckAfter(void)
{
    CheckSentCounters();
    if (!Csm_IsKeyEqual(Fuzz_UnlockKeyId, Fuzz_Model.unlockKey))
    {
        Fuzz_Violation("F-6", "使っている鍵が、替わるはずのないときに替わった（か、替わっていない）");
    }
    if ((!Csm_IsKeyEqual(Fuzz_UpdateKeyId, Fuzz_UpdateKey)) ||
        (!Csm_IsKeyEqual(Fuzz_SpeedKeyId, Fuzz_SpeedKey)))
    {
        Fuzz_Violation("F-6", "替えられないはずの鍵が替わった");
    }
    if (memcmp(Fuzz_StoredUnlockKey, Fuzz_Model.unlockKey, CSM_KEY_LENGTH) != 0)
    {
        Fuzz_Violation("F-6", "保存した鍵が、使うはずの鍵と違う");
    }
    if ((Fuzz_Actual.count != Fuzz_Expected.count) || (Fuzz_Actual.count > MAX_ITEMS))
    {
        Fuzz_Violation("F-7", "起きたことの数が違う");
    }
    for (uint32_t i = 0U; (i < Fuzz_Actual.count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &Fuzz_Actual.items[i];

        if ((i < Fuzz_Expected.count) && !IsSame(item, &Fuzz_Expected.items[i]))
        {
            Fuzz_Violation("F-7", "起きたことが違う");
        }
        Mix(item->event, strlen(item->event));
        Mix(&item->id, sizeof(item->id));
        Mix(&item->value, sizeof(item->value));
        Mix(item->data, sizeof(item->data));
    }
    if (Fuzz_Trace)
    {
        Fuzz_PrintList("起きたこと", &Fuzz_Actual);
    }
    Fuzz_Actual.count = 0U;
    Fuzz_Expected.count = 0U;
    Fuzz_FailCounter = Fuzz_FailKey = Fuzz_FailRandom = Fuzz_FailTx = false;
}

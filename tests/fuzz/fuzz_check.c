/* 照らし合わせ：起きたことが、決まり F-2〜F-8（docs/test-plans/DTE-15.md）に反していないか。
 * 模型を進める前に見る分 */
#include <string.h>

#include "BswM.h"
#include "fuzz_check.h"

#define PENDING_SIZE (88U)

_Static_assert(PENDING_SIZE == (sizeof(PendingFrame)), "PENDING_SIZE の値");

static const PendingFrame *FindDeliverable(Judgement judged, uint8_t index);
static uint8_t IsAnswerable(uint8_t command, uint8_t challengeIndex);
static void CheckSource(Judgement judged, Item item);
static void CheckAnswer(Judgement judged, const Item *item, uint8_t sent);
static void CheckKeyContent(const PendingFrame *update, const Item *item);
static void CheckKeyMotion(uint8_t arrivedMotion, uint64_t counter);
static void CheckIssued(void);
static void CheckSending(Judgement judged, const Item *item, uint8_t keyStored);
static void CheckItem(FuzzVerdict verdict, Item item);
static const PendingFrame *CopyUpdate(Judgement judged);

const Judgement Fuzz_NoFrame = {.verdict = NO_FRAME, .index = BSW_MAX_MESSAGES};

/* 本物が渡してよいフレーム：保存待ちの列にあるか、いま届いて認証に通ったもの。なければ NULL */
static const PendingFrame *FindDeliverable(Judgement judged, uint8_t index)
{
    static PendingFrame arriving;
    const Model *model;
    const PendingFrame *found;

    model = Fuzz_GetModel();
    found = Fuzz_FindPending(index);
    if ((found == NULL) && (judged.verdict == ACCEPT) && (judged.index == index))
    {
        (void)memset(&arriving, 0, PENDING_SIZE);
        arriving.judged = judged;
        arriving.motion = model->motion;
        found = &arriving;
    }
    else if (found != NULL)
    {
        if (found->dropped == TRUE)
        {
            found = NULL;
        }
        else
        {
            /* 渡してよい */
        }
    }
    else
    {
        /* ない */
    }
    return found;
}

/* 待っている操作への問いか。届いた時点で決めたものは、保存を待つ間も使える */
static uint8_t IsAnswerable(uint8_t command, uint8_t challengeIndex)
{
    const Model *model;
    const PendingFrame *held;
    uint8_t result;

    model = Fuzz_GetModel();
    held = Fuzz_FindPending(challengeIndex);
    result = Fuzz_IsWaiting(command);
    if (held != NULL)
    {
        if ((model->exchange[command].waiting == TRUE) && (model->exchange[command].arrived == TRUE))
        {
            result = TRUE;
        }
        else
        {
            result = FALSE;
        }
    }
    else
    {
        /* いま届いた */
    }
    return result;
}

/* F-2・F-3：渡した中身には、認証に通り、番号を保存したフレームがある */
static void CheckSource(Judgement judged, Item item)
{
    const FuzzSetup *setup;
    const PendingFrame *source;
    uint8_t from;

    setup = Fuzz_GetSetup();
    from = setup->updateIndex;
    if (item.kind == ITEM_RTE)
    {
        from = (uint8_t)item.id;
    }
    else
    {
        /* 鍵の保存は、鍵の更新から */
    }
    source = FindDeliverable(judged, from);
    if (source == NULL)
    {
        Fuzz_Violation("F-2", "渡してよいフレームがないのに、中身を渡した");
    }
    else if (item.stored != source->judged.counter)
    {
        Fuzz_Violation("F-3", "カウンターを保存する前に、中身を渡した");
    }
    else
    {
        /* 決まりどおり */
    }
}

/* F-5：要求を送ったのは、頼んだ問いに答えたときだけ */
static void CheckAnswer(Judgement judged, const Item *item, uint8_t sent)
{
    static uint8_t payload[BSW_MAX_PAYLOAD];
    const PendingFrame *challenge;
    SealInput with;
    uint8_t ok;
    uint8_t given;

    if (item != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    challenge = FindDeliverable(judged, Bsw_Messages[sent].challengeIndex);
    ok = IsAnswerable(sent, Bsw_Messages[sent].challengeIndex);
    if ((ok == TRUE) && (challenge != NULL))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    if (ok == TRUE)
    {
        with.cipher = Fuzz_ModelKey(Bsw_Messages[sent].keyId);
        with.challenge = challenge->judged.payload;
        with.counter = 0U; /* 開封では使わない */
        with.index = sent;
        ok = Fuzz_Unseal(with, item->data, payload);
        if (ok == FALSE)
        {
            Fuzz_Violation("F-5", "届いた問いと違う値で答えた");
        }
        else
        {
            /* 決まりどおり */
        }
    }
    else
    {
        Fuzz_Violation("F-5", "頼んでいない・期限の切れた・使い終わった問いに答えた");
    }
}

/* F-6：保存した鍵は、更新の中身と同じ。更新がなければ、update は全部 0 で、中身の確かめに通らない */
static void CheckKeyContent(const PendingFrame *update, const Item *item)
{
    const FuzzSetup *setup;
    int difference;
    uint8_t ok;
    uint8_t given;

    if ((update != NULL) && (item != NULL))
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    difference = memcmp(item->data, &update->judged.payload[UPDATE_KEY_AT], CSM_KEY_LENGTH);
    ok = Fuzz_IsUpdateValid(update->judged.payload);
    if ((ok == TRUE) && (update->judged.verdict == ACCEPT) && (item->id == setup->unlockKeyId) &&
        (difference == 0))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    if (ok == FALSE)
    {
        Fuzz_Violation("F-6", "決まりと違う中身で、鍵を保存しようとした");
    }
    else
    {
        /* 決まりどおり */
    }
}

/* F-6・F-8：鍵の更新は、停車中に届いたものだけ */
static void CheckKeyMotion(uint8_t arrivedMotion, uint64_t counter)
{
    const Model *model;
    const World *world;
    uint8_t ok;

    model = Fuzz_GetModel();
    world = Fuzz_GetWorld();
    if ((model->motion == BSWM_MOTION_STOPPED) && (arrivedMotion == BSWM_MOTION_STOPPED))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    if (ok == FALSE)
    {
        Fuzz_Violation("F-6", "停車中でないのに、鍵を保存しようとした");
    }
    else
    {
        /* 決まりどおり */
    }
    ok = Fuzz_UpdateWasStopped(counter);
    if ((ok == TRUE) || (world->useSwc == FALSE))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    if (ok == FALSE)
    {
        Fuzz_Violation("F-8", "先に届いた車速が停車中でないのに、鍵を保存しようとした");
    }
    else
    {
        /* 決まりどおりか、車の状態を入力が決めている */
    }
}

/* F-4：使える問いがないのに、要求が SWC に届いていないか */
static void CheckIssued(void)
{
    const ItemList *actual;
    const PendingFrame *pending;
    uint32_t i;
    uint32_t count;
    uint8_t index;
    uint8_t ok;

    actual = Fuzz_Actual();
    count = Fuzz_Min(actual->count, MAX_ITEMS);
    for (i = 0U; i < count; i++)
    {
        if (actual->items[i].kind == ITEM_RTE)
        {
            index = (uint8_t)actual->items[i].id;
            ok = Fuzz_IsIssued(index);
            pending = Fuzz_FindPending(index);
            if ((ok == TRUE) || (pending != NULL))
            {
                ok = TRUE;
            }
            else
            {
                ok = FALSE;
            }
            if (ok == FALSE)
            {
                Fuzz_Violation("F-4", "使える問いがないのに、要求が SWC に届いた");
            }
            else
            {
                /* 決まりどおり */
            }
        }
        else
        {
            /* 受け渡しではない */
        }
    }
}

/* F-5・F-6：送ったのが、要求なら問いへの答えか、鍵の更新の返事なら鍵を保存したあとか */
static void CheckSending(Judgement judged, const Item *item, uint8_t keyStored)
{
    const FuzzSetup *setup;
    uint32_t statusId;
    uint8_t sent;
    uint8_t status;
    uint8_t given;

    if (item != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    sent = Fuzz_IndexOfCanId(item->id, TRUE);
    if ((sent < BSW_MAX_MESSAGES) && (Bsw_Messages[sent].role == BSW_ROLE_COMMAND))
    {
        CheckAnswer(judged, item, sent);
    }
    else
    {
        /* 要求ではない */
    }
    status = Bsw_Messages[setup->updateIndex].statusIndex;
    statusId = Bsw_Messages[status].canId;
    if ((item->id == statusId) && (keyStored == FALSE))
    {
        Fuzz_Violation("F-6", "鍵を保存していないのに、返事をした");
    }
    else
    {
        /* 決まりどおり */
    }
}

/* 起きたこと1つだけで決まるもの */
static void CheckItem(FuzzVerdict verdict, Item item)
{

    if ((verdict < ACCEPT) && (item.kind != ITEM_EVENT))
    {
        Fuzz_Violation("F-2", "断るべきフレームで、保存・受け渡し・送信が起きた");
    }
    else
    {
        /* 通ったフレームか、記録だけ */
    }
    if ((item.kind == ITEM_COUNTER) && (item.value < item.stored))
    {
        Fuzz_Violation("F-3", "保存するカウンターが減った");
    }
    else
    {
        /* 決まりどおり */
    }
}

/* 届いている、鍵の更新の写し。なければ、全部 0 */
static const PendingFrame *CopyUpdate(Judgement judged)
{
    static PendingFrame update;
    const FuzzSetup *setup;
    const PendingFrame *found;

    setup = Fuzz_GetSetup();
    /* FindDeliverable は同じ置き場を使い回すので、更新の中身は写しておく */
    (void)memset(&update, 0, PENDING_SIZE);
    found = FindDeliverable(judged, setup->updateIndex);
    if (found != NULL)
    {
        update = *found;
    }
    else
    {
        /* 更新はない */
    }
    return &update;
}

void Fuzz_CheckBefore(Judgement judged)
{
    const ItemList *actual;
    const PendingFrame *update;
    const Item *item;
    uint32_t i;
    uint32_t count;
    uint8_t keyStored;

    update = CopyUpdate(judged);
    /* F-4 を先に見る。問いのない要求が届くと F-2 も破れるので、あとに見ると F-2 とだけ出る */
    CheckIssued();
    keyStored = FALSE;
    actual = Fuzz_Actual();
    count = Fuzz_Min(actual->count, MAX_ITEMS);
    for (i = 0U; i < count; i++)
    {
        item = &actual->items[i];
        CheckItem(judged.verdict, *item);
        if (item->kind == ITEM_RTE)
        {
            CheckSource(judged, *item);
        }
        else if (item->kind == ITEM_KEY)
        {
            CheckSource(judged, *item);
            CheckKeyContent(update, item);
            CheckKeyMotion(update->motion, item->stored);
            keyStored = item->ok;
        }
        else if (item->kind == ITEM_TX)
        {
            CheckSending(judged, item, keyStored);
        }
        else
        {
            /* ほかに見ることはない */
        }
    }
}

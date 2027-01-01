/* 照らし合わせ：起きたことが、決まり F-2〜F-8（docs/test-plans/DTE-15.md）に反していないか。
 * 模型を進める前に見る分 */
#include <string.h>

#include "BswM.h"
#include "fuzz_check.h"

#define RULE_F2 ("F-2")
#define RULE_F3 ("F-3")
#define RULE_F4 ("F-4")
#define RULE_F5 ("F-5")
#define RULE_F6 ("F-6")
#define RULE_F8 ("F-8")
#define TEXT_NO_SOURCE ("渡してよいフレームがないのに、中身を渡した")
#define TEXT_BEFORE_SAVE ("カウンターを保存する前に、中身を渡した")
#define TEXT_WRONG_ANSWER ("届いた問いと違う値で答えた")
#define TEXT_LATE_ANSWER ("頼んでいない・期限の切れた・使い終わった問いに答えた")
#define TEXT_KEY_CONTENT ("決まりと違う中身で、鍵を保存しようとした")
#define TEXT_KEY_MOVING ("停車中でないのに、鍵を保存しようとした")
#define TEXT_KEY_SPEED ("先に届いた車速が停車中でないのに、鍵を保存しようとした")
#define TEXT_NO_CHALLENGE ("使える問いがないのに、要求が SWC に届いた")
#define TEXT_EARLY_STATUS ("鍵を保存していないのに、返事をした")
#define TEXT_REJECTED_FRAME ("断るべきフレームで、保存・受け渡し・送信が起きた")
#define TEXT_COUNTER_BACK ("保存するカウンターが減った")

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

static PendingFrame Arriving; /* 届いたばかりのフレーム。FindDeliverable が番地を返す */

static PendingFrame KeptUpdate; /* 更新の写し。CopyUpdate が番地を返す */

/* 本物が渡してよいフレーム：保存待ちの列にあるか、いま届いて認証に通ったもの。なければ NULL */
static const PendingFrame *FindDeliverable(Judgement judged, uint8_t index)
{
    const Model *model;
    const PendingFrame *found;
    size_t length;

    model = Fuzz_GetModel();
    found = Fuzz_FindPending(index);
    if ((found == NULL) && (judged.verdict == ACCEPT) && (judged.index == index))
    {
        length = sizeof(Arriving);
        explicit_bzero(&Arriving, length);
        Arriving.judged = judged;
        Arriving.motion = model->motion;
        found = &Arriving;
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
        Fuzz_Violation(RULE_F2, TEXT_NO_SOURCE);
    }
    else if (item.stored != source->judged.counter)
    {
        Fuzz_Violation(RULE_F3, TEXT_BEFORE_SAVE);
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

    if (item != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    challenge = FindDeliverable(judged, Bsw_Messages[sent].challengeIndex);
    ok = IsAnswerable(sent, Bsw_Messages[sent].challengeIndex);
    if ((ok == TRUE) && (challenge != NULL))
    {
        with.cipher = Fuzz_ModelKey(Bsw_Messages[sent].keyId);
        with.challenge = challenge->judged.payload;
        with.counter = 0U; /* 開封では使わない */
        with.index = sent;
        ok = Fuzz_Unseal(with, item->data, payload);
        if (ok == FALSE)
        {
            Fuzz_Violation(RULE_F5, TEXT_WRONG_ANSWER);
        }
        else
        {
            /* 決まりどおり */
        }
    }
    else
    {
        Fuzz_Violation(RULE_F5, TEXT_LATE_ANSWER);
    }
    explicit_bzero(payload, BSW_MAX_PAYLOAD);
}

/* F-6：保存した鍵は、更新の中身と同じ。更新がなければ、update は全部 0 で、中身の確かめに通らない */
static void CheckKeyContent(const PendingFrame *update, const Item *item)
{
    const FuzzSetup *setup;
    int difference;
    uint8_t ok;

    if ((update != NULL) && (item != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    difference = memcmp(item->data, &update->judged.payload[UPDATE_KEY_AT], CSM_KEY_LENGTH);
    ok = Fuzz_IsUpdateValid(update->judged.payload);
    if ((ok == TRUE) && (update->judged.verdict == ACCEPT) && (item->id == setup->unlockKeyId) &&
        (difference == SAME))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    if (ok == FALSE)
    {
        Fuzz_Violation(RULE_F6, TEXT_KEY_CONTENT);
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
    uint8_t wasStopped;

    model = Fuzz_GetModel();
    world = Fuzz_GetWorld();
    if ((model->motion == BSWM_MOTION_STOPPED) && (arrivedMotion == BSWM_MOTION_STOPPED))
    {
        /* 決まりどおり */
    }
    else
    {
        Fuzz_Violation(RULE_F6, TEXT_KEY_MOVING);
    }
    wasStopped = Fuzz_UpdateWasStopped(counter);
    if ((wasStopped == TRUE) || (world->useSwc == FALSE))
    {
        /* 決まりどおりか、車の状態を入力が決めている */
    }
    else
    {
        Fuzz_Violation(RULE_F8, TEXT_KEY_SPEED);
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
    uint8_t issued;

    actual = Fuzz_Actual();
    count = Fuzz_Min(actual->count, MAX_ITEMS);
    for (i = 0U; i < count; i++)
    {
        if (actual->items[i].kind == ITEM_RTE)
        {
            index = (uint8_t)actual->items[i].id;
            issued = Fuzz_IsIssued(index);
            pending = Fuzz_FindPending(index);
            if ((issued == TRUE) || (pending != NULL))
            {
                /* 決まりどおり */
            }
            else
            {
                Fuzz_Violation(RULE_F4, TEXT_NO_CHALLENGE);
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

    if (item != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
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
        Fuzz_Violation(RULE_F6, TEXT_EARLY_STATUS);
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
        Fuzz_Violation(RULE_F2, TEXT_REJECTED_FRAME);
    }
    else
    {
        /* 通ったフレームか、記録だけ */
    }
    if ((item.kind == ITEM_COUNTER) && (item.value < item.stored))
    {
        Fuzz_Violation(RULE_F3, TEXT_COUNTER_BACK);
    }
    else
    {
        /* 決まりどおり */
    }
}

/* 届いている、鍵の更新の写し。なければ、全部 0 */
static const PendingFrame *CopyUpdate(Judgement judged)
{
    const FuzzSetup *setup;
    const PendingFrame *found;
    size_t length;

    setup = Fuzz_GetSetup();
    /* FindDeliverable は同じ置き場を使い回すので、更新の中身は写しておく */
    length = sizeof(KeptUpdate);
    explicit_bzero(&KeptUpdate, length);
    found = FindDeliverable(judged, setup->updateIndex);
    if (found != NULL)
    {
        KeptUpdate = *found;
    }
    else
    {
        /* 更新はない */
    }
    found = &KeptUpdate;
    return found;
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

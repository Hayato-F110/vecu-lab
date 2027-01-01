/* 照らし合わせ：模型を進めたあとに見る分。送ったカウンター・使っている鍵・起きたことの全部 */
#include <string.h>

#include "Csm.h"
#include "fuzz_check.h"

#define MAX_NONCES (128U)
#define RULE_F3 ("F-3")
#define RULE_F6 ("F-6")
#define RULE_F7 ("F-7")
#define TEXT_NONCE_REUSED ("同じ鍵と nonce の組を2度使った")
#define TEXT_UNKNOWN_ID ("送るはずのない CAN ID")
#define TEXT_COUNTER_NOT_SAVED ("保存していないカウンターで送った")
#define TEXT_KEY_IN_USE ("使っている鍵が、替わるはずのないときに替わった（か、替わっていない）")
#define TEXT_FIXED_KEY ("替えられないはずの鍵が替わった")
#define TEXT_STORED_KEY ("保存した鍵が、使うはずの鍵と違う")
#define TEXT_ITEM ("起きたことが違う")
#define TEXT_ITEM_COUNT ("起きたことの数が違う")

typedef struct
{
    uint8_t bytes[CSM_KEY_LENGTH]; /* 鍵 */
    uint32_t dataId;
    uint32_t spare; /* 大きさをそろえる */
    uint64_t counter;
} Nonce;

static void CheckNonce(uint8_t index, uint64_t counter);
static void CheckSentCounters(void);
static void RequireKeyRule(uint8_t ok, const char *text);
static void CheckKeys(void);
static uint8_t HasSameText(const Item *a, const Item *b);
static uint8_t IsSame(const Item *a, const Item *b);
static void CompareItem(uint32_t at);

static Nonce Nonces[MAX_NONCES];
static uint32_t NonceCount;

void Fuzz_ForgetNonces(void)
{
    NonceCount = 0U;
}

/* F-3：同じ鍵と nonce（暗号の計算に1回だけ使う値）の組を、2度使わない */
static void CheckNonce(uint8_t index, uint64_t counter)
{
    const uint8_t *key;
    uint32_t i;
    int difference;

    key = Fuzz_ModelKey(Bsw_Messages[index].keyId);
    for (i = 0U; i < NonceCount; i++)
    {
        difference = memcmp(Nonces[i].bytes, key, CSM_KEY_LENGTH);
        if ((Nonces[i].dataId == Bsw_Messages[index].dataId) && (Nonces[i].counter == counter) &&
            (difference == SAME))
        {
            Fuzz_Violation(RULE_F3, TEXT_NONCE_REUSED);
        }
        else
        {
            /* 別の組 */
        }
    }
    if (NonceCount < MAX_NONCES)
    {
        (void)memcpy(Nonces[NonceCount].bytes, key, CSM_KEY_LENGTH);
        Nonces[NonceCount].dataId = Bsw_Messages[index].dataId;
        Nonces[NonceCount].counter = counter;
        NonceCount++;
    }
    else
    {
        /* 覚えきれない。1つの入力では、ほとんど起きない */
    }
}

/* 送ったフレームの決まり。模型を進めたあとに呼ぶ（返事は、替えたあとの鍵で作るため） */
static void CheckSentCounters(void)
{
    const ItemList *actual;
    const Item *item;
    uint32_t i;
    uint32_t count;
    uint64_t counter;
    uint8_t index;

    actual = Fuzz_Actual();
    count = Fuzz_Min(actual->count, MAX_ITEMS);
    for (i = 0U; i < count; i++)
    {
        item = &actual->items[i];
        index = Fuzz_IndexOfCanId(item->id, TRUE);
        counter = Fuzz_GetNumber(item->data, COUNTER_BYTES);
        if (item->kind != ITEM_TX)
        {
            /* 送信ではない */
        }
        else if (index >= BSW_MAX_MESSAGES)
        {
            Fuzz_Violation(RULE_F7, TEXT_UNKNOWN_ID);
        }
        else if (counter > item->stored)
        {
            Fuzz_Violation(RULE_F3, TEXT_COUNTER_NOT_SAVED);
        }
        else
        {
            CheckNonce(index, counter);
        }
    }
}

static void RequireKeyRule(uint8_t ok, const char *text)
{

    if (text != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    if (ok == FALSE)
    {
        Fuzz_Violation(RULE_F6, text);
    }
    else
    {
        /* 決まりどおり */
    }
}

static void CheckKeys(void)
{
    const FuzzSetup *setup;
    const World *world;
    const Model *model;
    int difference;
    uint8_t same;
    uint8_t speedSame;

    setup = Fuzz_GetSetup();
    world = Fuzz_GetWorld();
    model = Fuzz_GetModel();
    same = Csm_IsKeyEqual(setup->unlockKeyId, model->unlockKey);
    RequireKeyRule(same, TEXT_KEY_IN_USE);
    same = Csm_IsKeyEqual(setup->updateKeyId, setup->updateKey);
    speedSame = Csm_IsKeyEqual(setup->speedKeyId, setup->speedKey);
    if ((same == TRUE) && (speedSame == TRUE))
    {
        same = TRUE;
    }
    else
    {
        same = FALSE;
    }
    RequireKeyRule(same, TEXT_FIXED_KEY);
    difference = memcmp(world->unlockKey, model->unlockKey, CSM_KEY_LENGTH);
    if (difference == SAME)
    {
        same = TRUE;
    }
    else
    {
        same = FALSE;
    }
    RequireKeyRule(same, TEXT_STORED_KEY);
}

/* 名前と中身が同じか */
static uint8_t HasSameText(const Item *a, const Item *b)
{
    int events;
    int sources;
    int contents;
    size_t length;
    uint8_t result;

    if ((a != NULL) && (b != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    events = strcmp(a->event, b->event);
    sources = strcmp(a->source, b->source);
    length = sizeof(a->data);
    contents = memcmp(a->data, b->data, length);
    if ((events == SAME) && (sources == SAME) && (contents == SAME))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

static uint8_t IsSame(const Item *a, const Item *b)
{
    uint8_t result;

    result = HasSameText(a, b);
    if ((a != NULL) && (b != NULL) && (result == TRUE) && (a->kind == b->kind) && (a->ok == b->ok) &&
        (a->id == b->id) && (a->value == b->value) && (a->length == b->length))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

/* F-7：at 番目に起きたことを、模型と比べ、要約に混ぜる */
static void CompareItem(uint32_t at)
{
    const ItemList *actual;
    const ItemList *expected;
    const Item *item;
    size_t length;
    uint8_t same;

    actual = Fuzz_Actual();
    expected = Fuzz_Expected();
    item = &actual->items[at];
    same = TRUE;
    if (at < expected->count)
    {
        same = IsSame(item, &expected->items[at]);
    }
    else
    {
        /* 数の違いは、別に見つける。使っていない置き場は、文字列が NULL なので読まない */
    }
    if (same == FALSE)
    {
        Fuzz_Violation(RULE_F7, TEXT_ITEM);
    }
    else
    {
        /* 模型と同じ */
    }
    length = strlen(item->event);
    Fuzz_MixBytes((const uint8_t *)item->event, length);
    length = sizeof(item->id);
    Fuzz_MixBytes((const uint8_t *)&item->id, length);
    length = sizeof(item->value);
    Fuzz_MixBytes((const uint8_t *)&item->value, length);
    length = sizeof(item->data);
    Fuzz_MixBytes(item->data, length);
}

void Fuzz_CheckAfter(void)
{
    static const Failures none = {.counter = FALSE};
    const ItemList *actual;
    const ItemList *expected;
    World *world;
    uint32_t i;
    uint32_t count;
    uint8_t same;

    CheckSentCounters();
    CheckKeys();
    actual = Fuzz_Actual();
    expected = Fuzz_Expected();
    if ((actual->count == expected->count) && (actual->count <= MAX_ITEMS))
    {
        same = TRUE;
    }
    else
    {
        same = FALSE;
    }
    if (same == FALSE)
    {
        Fuzz_Violation(RULE_F7, TEXT_ITEM_COUNT);
    }
    else
    {
        /* 模型と同じ */
    }
    count = Fuzz_Min(actual->count, MAX_ITEMS);
    for (i = 0U; i < count; i++)
    {
        CompareItem(i);
    }
    Fuzz_TraceItems();
    Fuzz_ClearItems();
    world = Fuzz_EditWorld();
    world->fail = none;
}

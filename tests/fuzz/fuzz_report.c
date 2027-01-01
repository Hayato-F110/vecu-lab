/* 届いた場面の数、違反、結果の表示、要約（ハッシュ） */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fuzz.h"

#define SIGHT_COUNT (43U)
#define SIGHT_FORMAT ("%s %s %u\n")
#define SUMMARY_FORMAT ("SUMMARY %s inputs=%u frames=%u digest=%016llx\n")
#define ITEM_FORMAT ("    %s %s %s id=0x%x value=%llu length=%u %s\n")
#define TITLE_FORMAT ("  %s:\n")
#define TITLE_HAPPENED ("起きたこと")
#define STOP_FORMAT ("VIOLATION %s %s tick=%u：%s\n")
#define TITLE_EXPECTED ("expected")
#define TITLE_ACTUAL ("actual")

typedef struct
{
    const char *name;
    uint8_t sender;   /* ecu_a で必ず起きるはず */
    uint8_t receiver; /* ecu_b で必ず起きるはず */
} Sight;

static void PrintSight(uint32_t at);
static void PrintItem(Item item);
static void PrintList(const char *title, const ItemList *list);
static void Stop(const char *rule, const char *text);

static const Sight Sights[SIGHT_COUNT] = {
    {"LENGTH_INVALID", TRUE, TRUE},
    {"FRESHNESS_FAILED", TRUE, TRUE},
    {"AUTH_FAILED", TRUE, TRUE},
    {"PAYLOAD_INVALID", TRUE, TRUE},
    {"NVM_WRITE_FAILED", TRUE, TRUE},
    {"COUNTER_EXHAUSTED", TRUE, TRUE},
    {"TX_FAILED", TRUE, TRUE},
    {"KEY_UPDATED", TRUE, TRUE},
    {"KEY_STORE_FAILED", TRUE, TRUE},
    {"KEY_UPDATE_DENIED_MOVING", TRUE, TRUE},
    {"KEY_UPDATE_DENIED_SPEED_UNKNOWN", TRUE, TRUE},
    {"CAN_READ_FAILED", TRUE, TRUE},
    {"RESTART", TRUE, TRUE},
    {"TICKS_SKIPPED", TRUE, TRUE},
    {"STATUS_SENT", TRUE, TRUE},
    {"OLD_KEY_REJECTED", TRUE, TRUE},
    {"NEW_KEY_ACCEPTED", TRUE, TRUE},
    {"REPLAY_REJECTED", TRUE, TRUE},
    {"CHALLENGE_MISSING", FALSE, TRUE},
    {"RANDOM_FAILED", FALSE, TRUE},
    {"CHALLENGE_SENT", FALSE, TRUE},
    {"UNLOCK_DELIVERED", FALSE, TRUE},
    {"STASHED_UNLOCK_REJECTED", FALSE, TRUE},
    {"SPEED_DELIVERED", FALSE, TRUE},
    {"SPEED_OUT_OF_RANGE", FALSE, TRUE},
    {"STASHED_SPEED_REJECTED", FALSE, TRUE},
    {"BOTH_CHALLENGES_ACTIVE", FALSE, TRUE},
    {"CHALLENGE_TIMEOUT", TRUE, FALSE},
    {"CHALLENGE_UNEXPECTED", TRUE, FALSE},
    {"COMMAND_SENT", TRUE, FALSE},
    {"SPEED_SENT", TRUE, FALSE},
    {"BOTH_WAITING", TRUE, FALSE},
    /* 保存を待つ道 */
    {"NVM_BUSY", TRUE, TRUE},
    {"NVM_LATE", TRUE, TRUE},
    {"KEY_REPLACED", TRUE, TRUE},
    {"DELIVERED_AFTER_WAIT", TRUE, TRUE},
    {"DROPPED_COUNTER_SAVED", TRUE, TRUE},
    {"SAVE_SURVIVED_RESTART", TRUE, TRUE},
    {"SAVE_VANISHED_AT_RESTART", TRUE, TRUE},
    {"SPEED_LOST", FALSE, TRUE},
    {"UPDATE_WAITED_FOR_SPEED", FALSE, TRUE},
    {"UNLOCKED", FALSE, TRUE},
    {"UNLOCK_DENIED", FALSE, TRUE},
};

static uint32_t SeenCounts[SIGHT_COUNT];
static uint32_t InputCount;
static uint32_t FrameCount;
static uint64_t Digest;
static uint64_t InputDigest;
static uint8_t Abandoned;

void Fuzz_Saw(const char *name)
{
    uint32_t i;
    int difference;

    if (name != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    for (i = 0U; i < SIGHT_COUNT; i++)
    {
        difference = strcmp(Sights[i].name, name);
        if (difference == SAME)
        {
            SeenCounts[i] = Fuzz_Next(SeenCounts[i]);
        }
        else
        {
            /* 別の場面 */
        }
    }
}

void Fuzz_CountFrame(void)
{
    FrameCount = Fuzz_Next(FrameCount);
}

static void PrintSight(uint32_t at)
{
    const char *state;

    state = "MISSING";
    if (SeenCounts[at] > NONE)
    {
        state = "SEEN";
    }
    else
    {
        /* 1回も起きていない */
    }
    (void)printf(SIGHT_FORMAT, state, Sights[at].name, SeenCounts[at]); /* 出なければ、fuzz.sh が気づく */
}

void Fuzz_PrintSummary(void)
{
    uint32_t i;
    const FuzzSetup *setup;
    uint8_t needed;

    setup = Fuzz_GetSetup();
    for (i = 0U; i < SIGHT_COUNT; i++)
    {
        needed = Sights[i].receiver;
        if (setup->isSender == TRUE)
        {
            needed = Sights[i].sender;
        }
        else
        {
            /* ecu_b */
        }
        if (needed == TRUE)
        {
            PrintSight(i);
        }
        else
        {
            /* この ECU では起きない */
        }
    }
    (void)printf(SUMMARY_FORMAT, Bsw_Ecu.name, InputCount, FrameCount, (unsigned long long)Digest);
    (void)fflush(stdout); /* 出なければ、fuzz.sh が SUMMARY の行がないことで気づく */
}

static void PrintItem(Item item)
{
    static const char *const names[] = {"event", "counter", "key", "rte", "lost", "tx"};
    const char *state;

    state = "failed";
    if (item.ok == TRUE)
    {
        state = "ok";
    }
    else
    {
        /* 失敗した */
    }
    /* 表示だけなので、書けたかは見ない */
    (void)fprintf(stderr, ITEM_FORMAT, names[item.kind], item.event, item.source, item.id,
                  (unsigned long long)item.value, item.length, state);
}

static void PrintList(const char *title, const ItemList *list)
{
    uint32_t i;
    uint32_t count;

    if ((title != NULL) && (list != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    /* 表示だけ。違反は、このあとの abort で必ず伝わるので、書けたかは見ない */
    (void)fprintf(stderr, TITLE_FORMAT, title);
    count = Fuzz_Min(list->count, MAX_ITEMS);
    for (i = 0U; i < count; i++)
    {
        PrintItem(list->items[i]);
    }
}

void Fuzz_TraceItems(void)
{
    const FuzzSetup *setup;
    const ItemList *actual;

    setup = Fuzz_GetSetup();
    if (setup->isTracing == TRUE)
    {
        actual = Fuzz_Actual();
        PrintList(TITLE_HAPPENED, actual);
    }
    else
    {
        /* 表示しない */
    }
}

/* 違反を表示して止まる */
static void Stop(const char *rule, const char *text)
{
    const World *world;
    const ItemList *list;
    uint32_t tick;

    if ((rule != NULL) && (text != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    world = Fuzz_GetWorld();
    tick = world->tick - world->startTick;
    /* 書けなくても、下の abort で止まる */
    (void)fprintf(stderr, STOP_FORMAT, rule, Bsw_Ecu.name, tick, text);
    list = Fuzz_Expected();
    PrintList(TITLE_EXPECTED, list);
    list = Fuzz_Actual();
    PrintList(TITLE_ACTUAL, list);
    (void)fflush(stderr); /* 書けなくても、次の行で止まる */
    abort();
}

void Fuzz_Violation(const char *rule, const char *text)
{
    const FuzzSetup *setup;
    int difference;
    uint8_t before;

    if ((rule != NULL) && (text != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    difference = 0;
    if (setup->onlyRule != NULL)
    {
        difference = strcmp(setup->onlyRule, rule);
    }
    else
    {
        /* 全部の決まりを見る */
    }
    before = Abandoned;
    Abandoned = TRUE;
    /* 先に別の決まりが破れた入力は、そこで捨てる（あとの違いは、その続きかもしれない） */
    if ((before == FALSE) && (difference == SAME))
    {
        Stop(rule, text);
    }
    else
    {
        /* 見ない決まりか、もう捨てた入力 */
    }
}

uint8_t Fuzz_IsAbandoned(void)
{
    return Abandoned;
}

void Fuzz_StartDigest(void)
{
    InputDigest = DIGEST_START;
    Abandoned = FALSE;
}

void Fuzz_MixBytes(const uint8_t *data, size_t length)
{
    size_t i;

    if (data != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    for (i = 0U; i < length; i++)
    {
        InputDigest = Fuzz_Mix(InputDigest, data[i]);
    }
}

uint64_t Fuzz_GetDigest(void)
{
    return InputDigest;
}

void Fuzz_AddDigest(void)
{
    Digest = Fuzz_Mix(Digest, InputDigest);
}

uint32_t Fuzz_CountInput(void)
{
    uint32_t before;

    before = InputCount;
    InputCount = Fuzz_Next(InputCount);
    return before;
}

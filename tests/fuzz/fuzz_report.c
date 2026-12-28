/* 届いた場面の数、違反、結果の表示、要約（ハッシュ） */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fuzz.h"

typedef struct
{
    const char *name;
    bool sender;   /* ecu_a で必ず起きるはず */
    bool receiver; /* ecu_b で必ず起きるはず */
} Sight;

static const Sight Sights[] = {
    {"LENGTH_INVALID", true, true},
    {"FRESHNESS_FAILED", true, true},
    {"AUTH_FAILED", true, true},
    {"PAYLOAD_INVALID", true, true},
    {"NVM_WRITE_FAILED", true, true},
    {"COUNTER_EXHAUSTED", true, true},
    {"TX_FAILED", true, true},
    {"KEY_UPDATED", true, true},
    {"KEY_STORE_FAILED", true, true},
    {"KEY_UPDATE_DENIED_MOVING", true, true},
    {"KEY_UPDATE_DENIED_SPEED_UNKNOWN", true, true},
    {"CAN_READ_FAILED", true, true},
    {"RESTART", true, true},
    {"STATUS_SENT", true, true},
    {"OLD_KEY_REJECTED", true, true},
    {"NEW_KEY_ACCEPTED", true, true},
    {"REPLAY_REJECTED", true, true},
    {"CHALLENGE_MISSING", false, true},
    {"RANDOM_FAILED", false, true},
    {"CHALLENGE_SENT", false, true},
    {"UNLOCK_DELIVERED", false, true},
    {"STASHED_UNLOCK_REJECTED", false, true},
    {"SPEED_DELIVERED", false, true},
    {"SPEED_OUT_OF_RANGE", false, true},
    {"STASHED_SPEED_REJECTED", false, true},
    {"BOTH_CHALLENGES_ACTIVE", false, true},
    {"CHALLENGE_TIMEOUT", true, false},
    {"CHALLENGE_UNEXPECTED", true, false},
    {"COMMAND_SENT", true, false},
    {"SPEED_SENT", true, false},
    {"BOTH_WAITING", true, false},
    /* 保存を待つ道 */
    {"NVM_BUSY", true, true},
    {"NVM_LATE", true, true},
    {"KEY_REPLACED", true, true},
    {"DELIVERED_AFTER_WAIT", true, true},
    {"DROPPED_COUNTER_SAVED", true, true},
    {"SAVE_SURVIVED_RESTART", true, true},
    {"SAVE_VANISHED_AT_RESTART", true, true},
    {"SPEED_LOST", false, true},
    {"UPDATE_WAITED_FOR_SPEED", false, true},
    {"UNLOCKED", false, true},
    {"UNLOCK_DENIED", false, true},
};

#define SIGHT_COUNT (42U)
_Static_assert((sizeof(Sights) / sizeof(Sights[0])) == SIGHT_COUNT, "場面の数を直す");

static uint32_t SeenCounts[SIGHT_COUNT];
static uint32_t InputCount;
static uint32_t FrameCount;
static uint64_t Digest;
static uint64_t InputDigest;
static bool Abandoned;

static void PrintSight(uint32_t at);
static void PrintItem(Item item);
static void PrintList(const char *title, const ItemList *list);
static void Stop(const char *rule, const char *text);

void Fuzz_Saw(const char *name)
{
    uint32_t i;
    int difference;
    bool given;

    given = (name != NULL);
    Fuzz_Require(given);
    for (i = 0U; i < SIGHT_COUNT; i++)
    {
        difference = strcmp(Sights[i].name, name);
        if (difference == 0)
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
    if (SeenCounts[at] > 0U)
    {
        state = "SEEN";
    }
    else
    {
        /* 1回も起きていない */
    }
    (void)printf("%s %s %u\n", state, Sights[at].name, SeenCounts[at]); /* 出なければ、fuzz.sh が気づく */
}

void Fuzz_PrintSummary(void)
{
    uint32_t i;
    const FuzzSetup *setup;
    bool needed;

    setup = Fuzz_GetSetup();
    for (i = 0U; i < SIGHT_COUNT; i++)
    {
        needed = Sights[i].receiver;
        if (setup->isSender == true)
        {
            needed = Sights[i].sender;
        }
        else
        {
            /* ecu_b */
        }
        if (needed == true)
        {
            PrintSight(i);
        }
        else
        {
            /* この ECU では起きない */
        }
    }
    (void)printf("SUMMARY %s inputs=%u frames=%u digest=%016llx\n", Bsw_Ecu.name, InputCount, FrameCount,
                 (unsigned long long)Digest);
    (void)fflush(stdout); /* 出なければ、fuzz.sh が SUMMARY の行がないことで気づく */
}

static void PrintItem(Item item)
{
    static const char *const names[] = {"event", "counter", "key", "rte", "lost", "tx"};
    const char *state;

    state = "failed";
    if (item.ok == true)
    {
        state = "ok";
    }
    else
    {
        /* 失敗した */
    }
    /* 表示だけなので、書けたかは見ない */
    (void)fprintf(stderr, "    %s %s %s id=0x%x value=%llu length=%u %s\n", names[item.kind], item.event,
                  item.source, item.id, (unsigned long long)item.value, item.length, state);
}

static void PrintList(const char *title, const ItemList *list)
{
    uint32_t i;
    uint32_t count;
    bool given;

    given = (title != NULL) && (list != NULL);
    Fuzz_Require(given);
    /* 表示だけ。違反は、このあとの abort で必ず伝わるので、書けたかは見ない */
    (void)fprintf(stderr, "  %s:\n", title);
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
    if (setup->isTracing == true)
    {
        actual = Fuzz_Actual();
        PrintList("起きたこと", actual);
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
    bool given;

    given = (rule != NULL) && (text != NULL);
    Fuzz_Require(given);
    world = Fuzz_GetWorld();
    tick = world->tick - world->startTick;
    /* 書けなくても、下の abort で止まる */
    (void)fprintf(stderr, "VIOLATION %s %s tick=%u：%s\n", rule, Bsw_Ecu.name, tick, text);
    list = Fuzz_Expected();
    PrintList("expected", list);
    list = Fuzz_Actual();
    PrintList("actual", list);
    (void)fflush(stderr); /* 書けなくても、次の行で止まる */
    abort();
}

void Fuzz_Violation(const char *rule, const char *text)
{
    const FuzzSetup *setup;
    int difference;
    bool stops;
    bool given;

    given = (rule != NULL) && (text != NULL);
    Fuzz_Require(given);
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
    /* 先に別の決まりが破れた入力は、そこで捨てる（あとの違いは、その続きかもしれない） */
    stops = (Abandoned == false) && (difference == 0);
    Abandoned = true;
    if (stops == true)
    {
        Stop(rule, text);
    }
    else
    {
        /* 見ない決まりか、もう捨てた入力 */
    }
}

bool Fuzz_IsAbandoned(void)
{
    return Abandoned;
}

void Fuzz_StartDigest(void)
{
    InputDigest = DIGEST_START;
    Abandoned = false;
}

void Fuzz_MixBytes(const uint8_t *data, size_t length)
{
    size_t i;
    bool given;

    given = (data != NULL);
    Fuzz_Require(given);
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

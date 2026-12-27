/* 共通：起きたこと（Fuzz_Actual）と、起きるはずのこと（Fuzz_Expected）の記録、数える処理、番号と値の助け */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "fuzz.h"

#define SPEED_DATA_ID (0x0140U) /* VehicleSpeed。ここから下は、docs/standard/02-requirements.md から書く */

ItemList Fuzz_Actual;
ItemList Fuzz_Expected;

Item *Fuzz_Add(ItemList *list, ItemKind kind)
{
    Item *const item = &list->items[(list->count < MAX_ITEMS) ? list->count : (MAX_ITEMS - 1U)];

    list->count++;
    (void)memset(item, 0, sizeof(*item));
    item->kind = kind;
    item->ok = true;
    item->event = "";
    item->source = "";
    return item;
}

uint64_t Fuzz_Mix(uint64_t digest, uint64_t value)
{
    const uint64_t prime = 0x100000001B3U; /* FNV-1a の決まりの素数（64 ビット） */

    return (digest ^ value) * prime;
}

/* 試験のための鍵や中身を、番号から作る（値をファイルにも、この文にも書かない） */
void Fuzz_Derive(uint8_t *out, uint32_t length, uint32_t kind, uint32_t number)
{
    /* SplitMix64（公開された、簡単な乱数の作り方）の決まりの値。散らばればよいので、最後の1段は省いた */
    const uint64_t step = 0x9E3779B97F4A7C15U;
    const uint64_t multiplier = 0xBF58476D1CE4E5B9U;
    uint64_t state = ((uint64_t)kind << 32U) | number;

    for (uint32_t i = 0U; i < length; i++)
    {
        state += step;
        uint64_t mixed = (state ^ (state >> 30U)) * multiplier;
        mixed ^= mixed >> 27U;
        out[i] = (uint8_t)(mixed >> 24U);
    }
}

typedef struct
{
    const char *name;
    bool sender;   /* ecu_a で必ず起きるはず */
    bool receiver; /* ecu_b で必ず起きるはず */
    uint64_t count;
} Sight;

static Sight Sights[] = {
    {"LENGTH_INVALID", true, true, 0U},
    {"FRESHNESS_FAILED", true, true, 0U},
    {"AUTH_FAILED", true, true, 0U},
    {"PAYLOAD_INVALID", true, true, 0U},
    {"NVM_WRITE_FAILED", true, true, 0U},
    {"COUNTER_EXHAUSTED", true, true, 0U},
    {"TX_FAILED", true, true, 0U},
    {"KEY_UPDATED", true, true, 0U},
    {"KEY_STORE_FAILED", true, true, 0U},
    {"KEY_UPDATE_DENIED_MOVING", true, true, 0U},
    {"KEY_UPDATE_DENIED_SPEED_UNKNOWN", true, true, 0U},
    {"CAN_READ_FAILED", true, true, 0U},
    {"RESTART", true, true, 0U},
    {"STATUS_SENT", true, true, 0U},
    {"OLD_KEY_REJECTED", true, true, 0U},
    {"NEW_KEY_ACCEPTED", true, true, 0U},
    {"REPLAY_REJECTED", true, true, 0U},
    {"CHALLENGE_MISSING", false, true, 0U},
    {"RANDOM_FAILED", false, true, 0U},
    {"CHALLENGE_SENT", false, true, 0U},
    {"UNLOCK_DELIVERED", false, true, 0U},
    {"STASHED_UNLOCK_REJECTED", false, true, 0U},
    {"SPEED_DELIVERED", false, true, 0U},
    {"SPEED_OUT_OF_RANGE", false, true, 0U},
    {"STASHED_SPEED_REJECTED", false, true, 0U},
    {"BOTH_CHALLENGES_ACTIVE", false, true, 0U},
    {"CHALLENGE_TIMEOUT", true, false, 0U},
    {"CHALLENGE_UNEXPECTED", true, false, 0U},
    {"COMMAND_SENT", true, false, 0U},
    {"SPEED_SENT", true, false, 0U},
    {"BOTH_WAITING", true, false, 0U},
    /* 保存を待つ道 */
    {"NVM_BUSY", true, true, 0U},
    {"NVM_LATE", true, true, 0U},
    {"KEY_REPLACED", true, true, 0U},
    {"DELIVERED_AFTER_WAIT", true, true, 0U},
    {"DROPPED_COUNTER_SAVED", true, true, 0U},
    {"SAVE_SURVIVED_RESTART", true, true, 0U},
    {"SAVE_VANISHED_AT_RESTART", true, true, 0U},
    {"SPEED_LOST", false, true, 0U},
    {"UPDATE_WAITED_FOR_SPEED", false, true, 0U},
    {"UNLOCKED", false, true, 0U},
    {"UNLOCK_DENIED", false, true, 0U},
};

#define SIGHT_COUNT (sizeof(Sights) / sizeof(Sights[0]))
uint64_t Fuzz_InputCount;
uint64_t Fuzz_FrameCount;
uint64_t Fuzz_Digest;
uint64_t Fuzz_InputDigest;
const char *Fuzz_OnlyRule;
bool Fuzz_Trace;
bool Fuzz_Abandoned;

void Fuzz_Saw(const char *name)
{
    for (size_t i = 0U; i < SIGHT_COUNT; i++)
    {
        if (strcmp(Sights[i].name, name) == 0)
        {
            Sights[i].count++;
        }
    }
}

void Fuzz_PrintSummary(void)
{
    for (size_t i = 0U; i < SIGHT_COUNT; i++)
    {
        const bool needed = Fuzz_IsSender ? Sights[i].sender : Sights[i].receiver;

        if (needed)
        {
            (void)printf("%s %s %llu\n", (Sights[i].count > 0U) ? "SEEN" : "MISSING", Sights[i].name,
                         (unsigned long long)Sights[i].count);
        }
    }
    (void)printf("SUMMARY %s inputs=%llu frames=%llu digest=%016llx\n", Bsw_Ecu.name,
                 (unsigned long long)Fuzz_InputCount, (unsigned long long)Fuzz_FrameCount,
                 (unsigned long long)Fuzz_Digest);
    (void)fflush(stdout); /* 出なければ、fuzz.sh が SUMMARY の行がないことで気づく */
}

void Fuzz_PrintList(const char *title, const ItemList *list)
{
    static const char *const Names[] = {"event", "counter", "key", "rte", "lost", "tx"};

    /* 表示だけ。違反は、このあとの abort で必ず伝わるので、書けたかは見ない */
    (void)fprintf(stderr, "  %s:\n", title);
    for (uint32_t i = 0U; (i < list->count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &list->items[i];

        /* 表示だけなので、書けたかは見ない */
        (void)fprintf(stderr, "    %s %s %s id=0x%x value=%llu length=%u %s\n", Names[item->kind],
                      item->event, item->source, item->id, (unsigned long long)item->value, item->length,
                      item->ok ? "ok" : "failed");
    }
}

void Fuzz_Violation(const char *rule, const char *text)
{
    if (!Fuzz_Abandoned)
    {
        /* 先に別の決まりが破れた入力は、そこで捨てる（あとの違いは、その続きかもしれない） */
        Fuzz_Abandoned = true;
        if ((Fuzz_OnlyRule == NULL) || (strcmp(Fuzz_OnlyRule, rule) == 0))
        {
            /* 書けなくても、下の abort で止まる */
            (void)fprintf(stderr, "VIOLATION %s %s tick=%u：%s\n", rule, Bsw_Ecu.name,
                          Fuzz_Tick - Fuzz_StartTick, text);
            Fuzz_PrintList("expected", &Fuzz_Expected);
            Fuzz_PrintList("actual", &Fuzz_Actual);
            (void)fflush(stderr); /* 書けなくても、次の行で止まる */
            abort();
        }
    }
}

uint8_t Fuzz_IndexOfDataId(uint32_t dataId)
{
    uint8_t found = BSW_MAX_MESSAGES;

    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (Bsw_Messages[i].dataId == dataId)
        {
            found = i;
        }
    }
    return found;
}

uint8_t Fuzz_IndexOfCanId(uint32_t canId, bool isTx)
{
    uint8_t found = BSW_MAX_MESSAGES;

    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if ((Bsw_Messages[i].canId == canId) && (Bsw_Messages[i].isTx == isTx))
        {
            found = i;
        }
    }
    return found;
}

/* 要求・開始の合図・問いの番号から、その組の要求の番号。組に入らないメッセージなら BSW_MAX_MESSAGES */
uint8_t Fuzz_CommandOf(uint8_t index)
{
    uint8_t found = BSW_MAX_MESSAGES;

    for (uint8_t i = 0U; i < Fuzz_CommandCount; i++)
    {
        const Bsw_MessageConfig *const command = &Bsw_Messages[Fuzz_Commands[i]];

        if ((index == Fuzz_Commands[i]) || (index == command->startIndex) ||
            (index == command->challengeIndex))
        {
            found = Fuzz_Commands[i];
        }
    }
    return found;
}

bool Fuzz_IsSpeed(uint8_t index)
{
    return Bsw_Messages[index].dataId == SPEED_DATA_ID;
}

void Fuzz_PutNumber(uint8_t *out, uint64_t value, uint32_t length)
{
    for (uint32_t i = 0U; i < length; i++)
    {
        out[i] = (uint8_t)(value >> (8U * (length - 1U - i)));
    }
}

uint64_t Fuzz_GetNumber(const uint8_t *in, uint32_t length)
{
    uint64_t value = 0U;

    for (uint32_t i = 0U; i < length; i++)
    {
        value = (value << 8U) | in[i];
    }
    return value;
}

bool Fuzz_IsZero(const uint8_t *data, uint32_t length)
{
    bool zero = true;

    for (uint32_t i = 0U; i < length; i++)
    {
        zero = zero && (data[i] == 0U);
    }
    return zero;
}

const uint8_t *Fuzz_ModelKey(uint8_t keyId)
{
    const uint8_t *key = Fuzz_UpdateKey;

    if (keyId == Fuzz_UnlockKeyId)
    {
        key = Fuzz_Model.unlockKey;
    }
    else if (keyId == Fuzz_SpeedKeyId)
    {
        key = Fuzz_SpeedKey;
    }
    else
    {
        /* 更新専用の鍵 */
    }
    return key;
}

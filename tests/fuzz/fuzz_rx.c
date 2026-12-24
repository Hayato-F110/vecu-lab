/* 受信フレームの解析のファジング（DTE-15。決まり F-1〜F-7 は docs/test-plans/DTE-15.md）。
 * 入力のバイト列を「操作」の列に読みかえ、本物の CanIf → SecPdu → Challenge・KeyM → Csm → Crypto に入れる。
 * 1操作ごとに、小さな模型（仕様から書いた、正しければこうなるはず）と照らし合わせ、違えば番号を出して止まる。
 * CAN・不揮発メモリー・乱数・時計は偽物。設定（Bsw_Cfg.c）と RTE は、ECU ごとに生成した本物を使う。
 * 同じ入力は、必ず同じ結果になる（入力の外の値を使わない）。
 */
#include <errno.h>
#include <linux/can.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>

#include "SecPdu_Parse.h"
#include "nvm_inline.h"

#define MAX_OPS (48U) /* CanIf が1周期に読む上限（64）より小さくする */
#define MAX_ITEMS (16U)
#define MAX_NONCES (128U)
#define SLOTS (8U)
#define RERUN_EVERY (16U)
#define FAKE_SOCKET (1000)
#define COUNTER_RESERVE (1024U)
#define INTERFACE "fuzz0"
#define SPEED_DATA_ID (0x0140U) /* VehicleSpeed。仕様（02）から書く */

/* ---- 本物から差し替えて呼ばれるもの（CMakeLists.txt で名前を替える） ---- */
int Fuzz_Socket(int domain, int type, int protocol);
int Fuzz_Setsockopt(int fd, int level, int name, const void *value, socklen_t length);
int Fuzz_Ioctl(int fd, unsigned long request, ...);
int Fuzz_Bind(int fd, const struct sockaddr *address, socklen_t length);
int Fuzz_Close(int fd);
ssize_t Fuzz_Read(int fd, void *buffer, size_t size);
ssize_t Fuzz_Write(int fd, const void *buffer, size_t size);
Std_ReturnType Real_Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
/* 同じ解析を Rust で書いたもの（tests/rust/parse.rs）。ECU には入れず、結果だけを比べる */
void Rust_Parse(const SecPdu_ParseEntry *table, uint8_t tableLength, uint32_t canId, const uint8_t *data,
                uint8_t length, SecPdu_ParseResult *result);
/* SWC は範囲の外。生成した設定が名前を使うので、空の関数を置く */
void KeyReceiver_Step(void);
void SpeedSender_Step(void);
void SpeedSender_ReportMotion(void);
void SmartUnlock_Step(void);
/* libFuzzer が呼ぶ入口 */
int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

/* ---- 外から見える出来事。本物の列と、模型の列を比べる ---- */
typedef enum
{
    ITEM_EVENT,   /* Dem_Report */
    ITEM_COUNTER, /* カウンターの保存 */
    ITEM_KEY,     /* 鍵の保存 */
    ITEM_RTE,     /* SWC への受け渡し */
    ITEM_TX       /* 送信 */
} ItemKind;

typedef struct
{
    ItemKind kind;
    bool ok;
    const char *event;
    const char *source;
    uint32_t id; /* data_id・鍵の番号・メッセージの番号・CAN ID */
    uint64_t value;
    uint8_t length;
    uint8_t data[CANFD_MAX_DLEN];
    uint64_t stored; /* そのとき保存ずみだったカウンター（比べない。F-3 で使う） */
} Item;

typedef struct
{
    Item items[MAX_ITEMS];
    uint32_t count;
} ItemList;

static ItemList Actual;
static ItemList Expected;

static Item *Add(ItemList *list, ItemKind kind)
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

/* ---- 入力。足りなければ 0 ---- */
static const uint8_t *Input;
static size_t InputLeft;

static uint8_t TakeByte(void)
{
    uint8_t value = 0U;

    if (InputLeft > 0U)
    {
        value = *Input;
        Input++;
        InputLeft--;
    }
    return value;
}

static uint64_t TakeNumber(uint32_t bytes)
{
    uint64_t value = 0U;

    for (uint32_t i = 0U; i < bytes; i++)
    {
        value = (value << 8U) | TakeByte();
    }
    return value;
}

/* 試験のための鍵や中身を、番号から作る（値をファイルにも、この文にも書かない） */
static void Derive(uint8_t *out, uint32_t length, uint32_t kind, uint32_t number)
{
    uint64_t state = ((uint64_t)kind << 32U) | number;

    for (uint32_t i = 0U; i < length; i++)
    {
        state += 0x9E3779B97F4A7C15U;
        uint64_t mixed = (state ^ (state >> 30U)) * 0xBF58476D1CE4E5B9U;
        mixed ^= mixed >> 27U;
        out[i] = (uint8_t)(mixed >> 24U);
    }
}

enum
{
    KIND_UNLOCK_KEY = 1,
    KIND_UPDATE_KEY,
    KIND_PEER_KEY,
    KIND_NEW_KEY,
    KIND_FILL,
    KIND_RANDOM,
    KIND_SPEED_KEY
};

/* ---- 偽物の状態 ---- */
static uint32_t Tick;
static uint32_t StartTick;
static uint32_t RandomCalls;
static uint8_t LastRandom[CHALLENGE_LENGTH];
static bool FailCounter, FailKey, FailRandom, FailTx;

static bool HasStored[BSW_MAX_MESSAGES];
static uint64_t Stored[BSW_MAX_MESSAGES];
static uint8_t StoredUnlockKey[CSM_KEY_LENGTH];
static uint8_t UpdateKey[CSM_KEY_LENGTH];
static uint8_t SpeedKey[CSM_KEY_LENGTH];
static uint8_t PeerKey[CSM_KEY_LENGTH];

/* 起動のときに、設定から決まる番号 */
static uint8_t Commands[BSW_MAX_MESSAGES]; /* 問いを使う要求（解錠・車速）の番号 */
static uint8_t CommandCount;
static uint8_t UpdateIndex;
static uint8_t UnlockKeyId;
static uint8_t UpdateKeyId;
static uint8_t SpeedKeyId;
static bool IsSender; /* ecu_a：要求の送り手 */

/* ---- 模型の状態 ---- */
/* 開始の合図・問い・要求の組。要求の番号ごとに1つで、ほかの組に影響しない */
typedef struct
{
    /* 受け手：出した問い */
    bool issued;
    uint32_t issuedTick;
    uint8_t issuedValue[CHALLENGE_LENGTH];
    uint8_t previousValue[CHALLENGE_LENGTH];
    /* 送り手：待っている操作 */
    bool waiting;
    uint32_t waitingTick;
    uint8_t waitingPayload[BSW_MAX_PAYLOAD];
} Exchange;

static struct
{
    uint64_t counter[BSW_MAX_MESSAGES];
    uint64_t reserved[BSW_MAX_MESSAGES];
    uint64_t stored[BSW_MAX_MESSAGES];
    bool exists[BSW_MAX_MESSAGES]; /* カウンターのファイルがある */
    uint8_t unlockKey[CSM_KEY_LENGTH];
    uint8_t previousKey[CSM_KEY_LENGTH];
    uint32_t keyChanges;
    uint8_t motion; /* SWC が最後に知らせた車の状態 */
    Exchange exchange[BSW_MAX_MESSAGES];
    /* CAN の口 */
    bool open;
    bool readFailed;
} Model;

typedef struct
{
    uint8_t key[CSM_KEY_LENGTH];
    uint32_t dataId;
    uint64_t counter;
} Nonce;
static Nonce Nonces[MAX_NONCES];
static uint32_t NonceCount;

/* ---- 数える：奥まで届いたかの確かめ（C-2） ---- */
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
};
#define SIGHT_COUNT (sizeof(Sights) / sizeof(Sights[0]))

static uint64_t InputCount;
static uint64_t FrameCount;
static uint64_t Digest;
static uint64_t InputDigest;
static const char *OnlyRule; /* 1つの決まりだけを見る（mutate.py が使う） */
static bool Trace;
static bool Abandoned;

static void Saw(const char *name)
{
    for (size_t i = 0U; i < SIGHT_COUNT; i++)
    {
        if (strcmp(Sights[i].name, name) == 0)
        {
            Sights[i].count++;
        }
    }
}

static void PrintSummary(void)
{
    for (size_t i = 0U; i < SIGHT_COUNT; i++)
    {
        const bool needed = IsSender ? Sights[i].sender : Sights[i].receiver;

        if (needed)
        {
            (void)printf("%s %s %llu\n", (Sights[i].count > 0U) ? "SEEN" : "MISSING", Sights[i].name,
                         (unsigned long long)Sights[i].count);
        }
    }
    (void)printf("SUMMARY %s inputs=%llu frames=%llu digest=%016llx\n", Bsw_EcuName,
                 (unsigned long long)InputCount, (unsigned long long)FrameCount, (unsigned long long)Digest);
    (void)fflush(stdout);
}

static void PrintList(const char *title, const ItemList *list)
{
    static const char *const Names[] = {"event", "counter", "key", "rte", "tx"};

    (void)fprintf(stderr, "  %s:\n", title);
    for (uint32_t i = 0U; (i < list->count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &list->items[i];

        (void)fprintf(stderr, "    %s %s %s id=0x%x value=%llu length=%u %s\n", Names[item->kind],
                      item->event, item->source, item->id, (unsigned long long)item->value, item->length,
                      item->ok ? "ok" : "failed");
    }
}

static void Violation(const char *rule, const char *text)
{
    if (!Abandoned)
    {
        /* 先に別の決まりが破れた入力は、そこで捨てる（あとの違いは、その続きかもしれない） */
        Abandoned = true;
        if ((OnlyRule == NULL) || (strcmp(OnlyRule, rule) == 0))
        {
            (void)fprintf(stderr, "VIOLATION %s %s tick=%u：%s\n", rule, Bsw_EcuName, Tick - StartTick, text);
            PrintList("expected", &Expected);
            PrintList("actual", &Actual);
            (void)fflush(stderr);
            abort();
        }
    }
}

/* ---- 番号と値の小さな助け ---- */
static uint8_t IndexOfDataId(uint32_t dataId)
{
    uint8_t found = BSW_MAX_MESSAGES;

    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
    {
        if (Bsw_Messages[i].dataId == dataId)
        {
            found = i;
        }
    }
    return found;
}

static uint8_t IndexOfCanId(uint32_t canId, bool isTx)
{
    uint8_t found = BSW_MAX_MESSAGES;

    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
    {
        if ((Bsw_Messages[i].canId == canId) && (Bsw_Messages[i].isTx == isTx))
        {
            found = i;
        }
    }
    return found;
}

/* 要求・開始の合図・問いの番号から、その組の要求の番号。組に入らないメッセージなら BSW_MAX_MESSAGES */
static uint8_t CommandOf(uint8_t index)
{
    uint8_t found = BSW_MAX_MESSAGES;

    for (uint8_t i = 0U; i < CommandCount; i++)
    {
        const Bsw_MessageConfig *const command = &Bsw_Messages[Commands[i]];

        if ((index == Commands[i]) || (index == command->startIndex) || (index == command->challengeIndex))
        {
            found = Commands[i];
        }
    }
    return found;
}

static bool IsSpeed(uint8_t index)
{
    return Bsw_Messages[index].dataId == SPEED_DATA_ID;
}

static void PutNumber(uint8_t *out, uint64_t value, uint32_t length)
{
    for (uint32_t i = 0U; i < length; i++)
    {
        out[i] = (uint8_t)(value >> (8U * (length - 1U - i)));
    }
}

static uint64_t GetNumber(const uint8_t *in, uint32_t length)
{
    uint64_t value = 0U;

    for (uint32_t i = 0U; i < length; i++)
    {
        value = (value << 8U) | in[i];
    }
    return value;
}

static bool IsZero(const uint8_t *data, uint32_t length)
{
    bool zero = true;

    for (uint32_t i = 0U; i < length; i++)
    {
        zero = zero && (data[i] == 0U);
    }
    return zero;
}

static const uint8_t *ModelKey(uint8_t keyId)
{
    const uint8_t *key = UpdateKey;

    if (keyId == UnlockKeyId)
    {
        key = Model.unlockKey;
    }
    else if (keyId == SpeedKeyId)
    {
        key = SpeedKey;
    }
    else
    {
        /* 更新専用の鍵 */
    }
    return key;
}

/* ---- 模型の側のフレームの組み立てと確かめ。仕様（01・02）から、SecPdu.c とは別に書いた ---- */
typedef struct
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[6U + CHALLENGE_LENGTH];
    Csm_AeadInput in;
} Aead;

static void PrepareAead(Aead *aead, uint8_t index, uint64_t counter, const uint8_t *challenge)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[index];

    (void)memset(aead, 0, sizeof(*aead));
    PutNumber(aead->nonce, (uint64_t)message->dataId << 16U, 4U);
    PutNumber(&aead->nonce[4], counter, 8U);
    PutNumber(aead->aad, ((uint64_t)message->canId << 16U) | message->dataId, 6U);
    aead->in.nonce = aead->nonce;
    aead->in.aad = aead->aad;
    aead->in.aadLength = 6U;
    aead->in.inputLength = message->payloadLength;
    if (challenge != NULL)
    {
        (void)memcpy(&aead->aad[6], challenge, CHALLENGE_LENGTH);
        aead->in.aadLength += CHALLENGE_LENGTH;
    }
}

static void Seal(uint8_t index, const uint8_t *key, uint64_t counter, const uint8_t *challenge,
                 const uint8_t *payload, uint8_t *frame)
{
    const uint8_t length = Bsw_Messages[index].payloadLength;
    Aead aead;

    PrepareAead(&aead, index, counter, challenge);
    aead.in.input = payload;
    PutNumber(frame, counter, 8U);
    if (Crypto_Encrypt(key, &aead.in, &frame[8], &frame[8U + length]) != E_OK)
    {
        abort(); /* 試験の側の誤り */
    }
}

static bool Unseal(uint8_t index, const uint8_t *key, const uint8_t *challenge, const uint8_t *frame,
                   uint8_t *payload)
{
    const uint8_t length = Bsw_Messages[index].payloadLength;
    Aead aead;

    PrepareAead(&aead, index, GetNumber(frame, 8U), challenge);
    aead.in.input = &frame[8];
    return Crypto_Decrypt(key, &aead.in, &frame[8U + length], payload) == E_OK;
}

/* ---- 偽物：不揮発メモリー ---- */
Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    const uint8_t index = IndexOfDataId(blockId);
    Std_ReturnType result = E_NOT_OK;

    if (index < BSW_MAX_MESSAGES)
    {
        *value = Stored[index];
        result = HasStored[index] ? E_OK : E_NO_DATA;
    }
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    const uint8_t index = IndexOfDataId(blockId);
    Item *const item = Add(&Actual, ITEM_COUNTER);

    item->id = blockId;
    item->value = value;
    item->ok = (!FailCounter) && (index < BSW_MAX_MESSAGES);
    if (index < BSW_MAX_MESSAGES)
    {
        item->stored = Stored[index];
    }
    if (item->ok)
    {
        Stored[index] = value;
        HasStored[index] = true;
    }
    return item->ok ? E_OK : E_NOT_OK;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result = E_OK;

    if (keyId == UnlockKeyId)
    {
        (void)memcpy(key, StoredUnlockKey, CSM_KEY_LENGTH);
    }
    else if (keyId == UpdateKeyId)
    {
        (void)memcpy(key, UpdateKey, CSM_KEY_LENGTH);
    }
    else if (keyId == SpeedKeyId)
    {
        (void)memcpy(key, SpeedKey, CSM_KEY_LENGTH);
    }
    else
    {
        result = E_NOT_OK;
    }
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Item *const item = Add(&Actual, ITEM_KEY);

    item->id = keyId;
    item->ok = !FailKey;
    item->length = CSM_KEY_LENGTH;
    item->stored = Stored[UpdateIndex];
    (void)memcpy(item->data, key, CSM_KEY_LENGTH);
    if (item->ok && (keyId == UnlockKeyId))
    {
        (void)memcpy(StoredUnlockKey, key, CSM_KEY_LENGTH);
    }
    return item->ok ? E_OK : E_NOT_OK;
}

/* ---- 偽物：乱数・時計・出来事・RTE ---- */
Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length)
{
    Std_ReturnType result = E_NOT_OK;

    if ((!FailRandom) && (length == CHALLENGE_LENGTH))
    {
        RandomCalls++; /* 呼ぶたびに違う値 */
        Derive(LastRandom, CHALLENGE_LENGTH, KIND_RANDOM, RandomCalls);
        (void)memcpy(output, LastRandom, CHALLENGE_LENGTH);
        result = E_OK;
    }
    return result;
}

uint32_t Os_GetTick(void)
{
    return Tick;
}

void Dem_Report(const char *event, const char *source)
{
    Item *const item = Add(&Actual, ITEM_EVENT);

    item->event = event;
    item->source = source;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Item *const item = Add(&Actual, ITEM_RTE);

    item->id = messageIndex;
    item->length = Bsw_Messages[messageIndex].payloadLength;
    item->stored = Stored[messageIndex];
    (void)memcpy(item->data, payload, item->length);
    return Real_Rte_OnMessage(messageIndex, payload);
}

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    (void)ioIndex;
    (void)value;
    return E_OK;
}

void KeyReceiver_Step(void)
{
}

void SpeedSender_Step(void)
{
}

void SpeedSender_ReportMotion(void)
{
}

void SmartUnlock_Step(void)
{
}

/* ---- 模型：1つの操作で起きるはずのことを Expected に並べる ---- */
static void ExpectEvent(const char *event, const char *source)
{
    Item *const item = Add(&Expected, ITEM_EVENT);

    item->event = event;
    item->source = source;
    Saw(event);
}

/* 失敗したときの記録は、頼んだ側ごとに違うので、ここでは並べない */
static bool ExpectStore(uint8_t index, uint64_t value)
{
    Item *const item = Add(&Expected, ITEM_COUNTER);

    item->id = Bsw_Messages[index].dataId;
    item->value = value;
    item->ok = !FailCounter;
    if (item->ok)
    {
        Model.stored[index] = value;
        Model.exists[index] = true;
    }
    return item->ok;
}

static bool ExpectSend(uint8_t index, const uint8_t *payload, const uint8_t *challenge)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[index];
    bool ok = true;

    if (Model.counter[index] > (UINT64_MAX - COUNTER_RESERVE))
    {
        ExpectEvent("COUNTER_EXHAUSTED", message->name);
        ok = false;
    }
    else
    {
        /* 残りが半分になったら、次を予約する。失敗しても、今の予約の中なら送れる */
        if (((Model.reserved[index] - Model.counter[index]) <= (COUNTER_RESERVE / 2U)) &&
            ExpectStore(index, Model.counter[index] + COUNTER_RESERVE))
        {
            Model.reserved[index] = Model.counter[index] + COUNTER_RESERVE;
        }
        if (Model.counter[index] >= Model.reserved[index])
        {
            ExpectEvent("NVM_WRITE_FAILED", message->name);
            ok = false;
        }
    }
    if (ok)
    {
        Item *const item = Add(&Expected, ITEM_TX);

        Model.counter[index]++;
        item->id = message->canId;
        item->length = (uint8_t)(SECPDU_OVERHEAD + message->payloadLength);
        Seal(index, ModelKey(message->keyId), Model.counter[index], challenge, payload, item->data);
        item->ok = Model.open && (!FailTx);
        ok = item->ok;
        if (!ok)
        {
            ExpectEvent("TX_FAILED", message->name);
        }
    }
    return ok;
}

static bool IsIssued(uint8_t command)
{
    const Exchange *const exchange = &Model.exchange[command];

    return exchange->issued && ((Tick - exchange->issuedTick) < Bsw_Messages[command].timeoutTicks);
}

static bool IsWaiting(uint8_t command)
{
    const Exchange *const exchange = &Model.exchange[command];

    return exchange->waiting && ((Tick - exchange->waitingTick) < Bsw_Messages[command].timeoutTicks);
}

/* 2つの組が同時に生きている場面まで届いたか（組の取り違えは、ここでしか見つからない） */
static void SawBoth(bool (*isActive)(uint8_t command), const char *name)
{
    uint32_t active = 0U;

    for (uint8_t i = 0U; i < CommandCount; i++)
    {
        active += isActive(Commands[i]) ? 1U : 0U;
    }
    if (active > 1U)
    {
        Saw(name);
    }
}

/* フレームの判定。模型の状態は変えない */
typedef enum
{
    REJECT_SILENT,
    REJECT_LENGTH,
    REJECT_FRESHNESS,
    REJECT_CHALLENGE,
    REJECT_AUTH,
    ACCEPT
} Verdict;

typedef enum
{
    FROM_INPUT,
    FROM_REPLAY,
    FROM_STASH
} Origin;

typedef struct
{
    struct canfd_frame frame;
    ssize_t size;
    Origin origin;
    bool wasValid; /* 取っておいたときに流していれば、通っていた */
} Incoming;

typedef struct
{
    Verdict verdict;
    uint8_t index;
    uint64_t counter;
    uint8_t payload[BSW_MAX_PAYLOAD];
} Judgement;

static Judgement Judge(const Incoming *incoming)
{
    const struct canfd_frame *const frame = &incoming->frame;
    Judgement judged = {.verdict = REJECT_SILENT, .index = BSW_MAX_MESSAGES};

    if ((incoming->size == (ssize_t)CANFD_MTU) && (frame->len <= CANFD_MAX_DLEN))
    {
        judged.index = IndexOfCanId(frame->can_id, false);
    }
    if (judged.index < BSW_MAX_MESSAGES)
    {
        const Bsw_MessageConfig *const message = &Bsw_Messages[judged.index];
        const bool isCommand = (message->role == BSW_ROLE_COMMAND);

        judged.counter = GetNumber(frame->data, 8U);
        if (frame->len != (8U + message->payloadLength + 16U))
        {
            judged.verdict = REJECT_LENGTH;
        }
        else if (judged.counter <= Model.counter[judged.index])
        {
            judged.verdict = REJECT_FRESHNESS;
        }
        else if (isCommand && !IsIssued(judged.index))
        {
            judged.verdict = REJECT_CHALLENGE;
        }
        else if (!Unseal(judged.index, ModelKey(message->keyId),
                         isCommand ? Model.exchange[judged.index].issuedValue : NULL, frame->data,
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

static bool IsUpdateValid(const uint8_t *payload)
{
    return (payload[0] == UnlockKeyId) && IsZero(&payload[1], 7U) &&
           (memcmp(&payload[8], UpdateKey, CSM_KEY_LENGTH) != 0) &&
           (memcmp(&payload[8], SpeedKey, CSM_KEY_LENGTH) != 0);
}

static void ExpectDelivery(const Judgement *judged)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[judged->index];
    const uint8_t command = CommandOf(judged->index);
    Exchange *const exchange = &Model.exchange[command % BSW_MAX_MESSAGES];
    bool valid = true;

    if (message->role == BSW_ROLE_START)
    {
        valid = IsZero(judged->payload, message->payloadLength);
        if (valid)
        {
            exchange->issued = false;
            if (FailRandom)
            {
                ExpectEvent("RANDOM_FAILED", Bsw_Messages[message->challengeIndex].name);
            }
            else if (ExpectSend(message->challengeIndex, LastRandom, NULL))
            {
                (void)memcpy(exchange->previousValue, exchange->issuedValue, CHALLENGE_LENGTH);
                (void)memcpy(exchange->issuedValue, LastRandom, CHALLENGE_LENGTH);
                exchange->issuedTick = Tick;
                exchange->issued = true;
                Saw("CHALLENGE_SENT");
                SawBoth(IsIssued, "BOTH_CHALLENGES_ACTIVE");
            }
            else
            {
                /* 送れなかった問いは使わない */
            }
        }
    }
    else if (message->role == BSW_ROLE_CHALLENGE)
    {
        if (IsWaiting(command))
        {
            exchange->waiting = false;
            if (ExpectSend(command, exchange->waitingPayload, judged->payload))
            {
                Saw(IsSpeed(command) ? "SPEED_SENT" : "COMMAND_SENT");
            }
        }
        else
        {
            ExpectEvent("CHALLENGE_UNEXPECTED", message->name);
        }
    }
    else if (message->role == BSW_ROLE_KEY_UPDATE)
    {
        valid = IsUpdateValid(judged->payload);
        if (valid && (Model.motion == BSWM_MOTION_MOVING))
        {
            ExpectEvent("KEY_UPDATE_DENIED_MOVING", message->name);
        }
        else if (valid && (Model.motion != BSWM_MOTION_STOPPED))
        {
            ExpectEvent("KEY_UPDATE_DENIED_SPEED_UNKNOWN", message->name);
        }
        else if (valid)
        {
            Item *const item = Add(&Expected, ITEM_KEY);

            item->id = UnlockKeyId;
            item->ok = !FailKey;
            item->length = CSM_KEY_LENGTH;
            (void)memcpy(item->data, &judged->payload[8], CSM_KEY_LENGTH);
            if (FailKey)
            {
                ExpectEvent("KEY_STORE_FAILED", message->name);
            }
            else
            {
                uint8_t status[KEYM_STATUS_LENGTH];

                (void)memcpy(Model.previousKey, Model.unlockKey, CSM_KEY_LENGTH);
                (void)memcpy(Model.unlockKey, &judged->payload[8], CSM_KEY_LENGTH);
                Model.keyChanges++;
                for (uint8_t i = 0U; i < CommandCount; i++)
                {
                    /* 前の鍵のときの問いと待ちは捨てる。車速の組も、いっしょに捨てる */
                    Model.exchange[Commands[i]].issued = false;
                    Model.exchange[Commands[i]].waiting = false;
                }
                ExpectEvent("KEY_UPDATED", message->name);
                PutNumber(status, judged->counter, KEYM_STATUS_LENGTH);
                if (ExpectSend(message->statusIndex, status, NULL))
                {
                    Saw("STATUS_SENT");
                }
            }
        }
    }
    else
    {
        Item *const item = Add(&Expected, ITEM_RTE);

        item->id = judged->index;
        item->length = message->payloadLength;
        (void)memcpy(item->data, judged->payload, item->length);
        if (IsSpeed(judged->index))
        {
            /* VehicleSpeed：0〜250 km/h と、分からない（254） */
            valid = (judged->payload[0] <= 250U) || (judged->payload[0] == 254U);
            Saw(valid ? "SPEED_DELIVERED" : "SPEED_OUT_OF_RANGE");
        }
        else
        {
            valid = (judged->payload[0] <= 1U); /* KeyRequest：NONE か UNLOCK */
            if (valid && (judged->payload[0] == 1U))
            {
                Saw("UNLOCK_DELIVERED");
            }
        }
    }
    if (!valid)
    {
        ExpectEvent("PAYLOAD_INVALID", message->name);
    }
}

static struct canfd_frame Accepted[SLOTS];
static uint32_t AcceptedCount;

/* 断られた理由が、鍵が前のものだったことだけか（前の鍵でなら、開封できるか） */
static bool IsOnlyKeyOld(uint8_t index, const uint8_t *frame)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[index];
    const uint8_t *const challenge =
        (message->role == BSW_ROLE_COMMAND) ? Model.exchange[index].issuedValue : NULL;
    uint8_t payload[BSW_MAX_PAYLOAD];

    return (message->keyId == UnlockKeyId) && (Model.keyChanges > 0U) &&
           Unseal(index, Model.previousKey, challenge, frame, payload);
}

static void ExpectFrame(const Incoming *incoming, const Judgement *judged)
{
    if (judged->index < BSW_MAX_MESSAGES)
    {
        const Bsw_MessageConfig *const message = &Bsw_Messages[judged->index];

        switch (judged->verdict)
        {
            case REJECT_LENGTH:
                ExpectEvent("LENGTH_INVALID", message->name);
                break;
            case REJECT_FRESHNESS:
                ExpectEvent("FRESHNESS_FAILED", message->name);
                break;
            case REJECT_CHALLENGE:
                ExpectEvent("CHALLENGE_MISSING", message->name);
                break;
            case REJECT_AUTH:
                ExpectEvent("AUTH_FAILED", message->name);
                if ((incoming->origin == FROM_INPUT) && IsOnlyKeyOld(judged->index, incoming->frame.data))
                {
                    Saw("OLD_KEY_REJECTED");
                }
                break;
            case ACCEPT:
                if (message->role == BSW_ROLE_COMMAND)
                {
                    Model.exchange[judged->index].issued = false; /* 認証に通った要求1回で使い終わる */
                }
                if (ExpectStore(judged->index, judged->counter))
                {
                    Model.counter[judged->index] = judged->counter;
                    Accepted[AcceptedCount % SLOTS] = incoming->frame;
                    AcceptedCount++;
                    if ((message->keyId == UnlockKeyId) && (Model.keyChanges > 0U))
                    {
                        Saw("NEW_KEY_ACCEPTED");
                    }
                    ExpectDelivery(judged);
                }
                else
                {
                    ExpectEvent("NVM_WRITE_FAILED", message->name);
                }
                break;
            case REJECT_SILENT:
            default:
                break;
        }
        if ((judged->verdict != ACCEPT) && (incoming->origin == FROM_REPLAY))
        {
            Saw("REPLAY_REJECTED");
        }
        /* カウンターは新しいのに、問いで断られたものだけを数える（止めておく攻撃。TS-006） */
        if (((judged->verdict == REJECT_CHALLENGE) || (judged->verdict == REJECT_AUTH)) &&
            incoming->wasValid && (message->role == BSW_ROLE_COMMAND))
        {
            Saw(IsSpeed(judged->index) ? "STASHED_SPEED_REJECTED" : "STASHED_UNLOCK_REJECTED");
        }
    }
}

/* ---- 照らし合わせ ---- */

/* 送ったフレームの決まり。模型を進めたあとに呼ぶ（返事は、替えたあとの鍵で作るため） */
static void CheckSentCounters(void)
{
    for (uint32_t i = 0U; (i < Actual.count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &Actual.items[i];

        if (item->kind == ITEM_TX)
        {
            const uint8_t index = IndexOfCanId(item->id, true);
            const uint64_t counter = GetNumber(item->data, 8U);
            const uint8_t *key;

            if (index >= BSW_MAX_MESSAGES)
            {
                Violation("F-7", "送るはずのない CAN ID");
                break;
            }
            key = ModelKey(Bsw_Messages[index].keyId);
            if (counter > item->stored)
            {
                Violation("F-3", "保存していないカウンターで送った");
            }
            for (uint32_t n = 0U; n < NonceCount; n++)
            {
                if ((Nonces[n].dataId == Bsw_Messages[index].dataId) && (Nonces[n].counter == counter) &&
                    (memcmp(Nonces[n].key, key, CSM_KEY_LENGTH) == 0))
                {
                    Violation("F-3", "同じ鍵と nonce の組を2度使った");
                }
            }
            if (NonceCount < MAX_NONCES)
            {
                (void)memcpy(Nonces[NonceCount].key, key, CSM_KEY_LENGTH);
                Nonces[NonceCount].dataId = Bsw_Messages[index].dataId;
                Nonces[NonceCount].counter = counter;
                NonceCount++;
            }
        }
    }
}

/* 模型を進める前に見る決まり。judged がなければ、フレーム以外の操作 */
static void CheckBefore(const Judgement *judged)
{
    const bool accepted = (judged != NULL) && (judged->verdict == ACCEPT);
    const Bsw_MessageRole role = accepted ? Bsw_Messages[judged->index].role : BSW_ROLE_PLAIN;
    bool keyStored = false;

    /* F-4 を先に見る。問いのない要求が届くと F-2 も破れるので、あとに見ると F-2 とだけ出る */
    for (uint32_t i = 0U; (i < Actual.count) && (i < MAX_ITEMS); i++)
    {
        if ((Actual.items[i].kind == ITEM_RTE) && !IsIssued((uint8_t)Actual.items[i].id))
        {
            Violation("F-4", "使える問いがないのに、要求が SWC に届いた");
        }
    }
    for (uint32_t i = 0U; (i < Actual.count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &Actual.items[i];

        if ((judged != NULL) && (!accepted) && (item->kind != ITEM_EVENT))
        {
            Violation("F-2", "断るべきフレームで、保存・受け渡し・送信が起きた");
        }
        if ((item->kind == ITEM_COUNTER) && (item->value < item->stored))
        {
            Violation("F-3", "保存するカウンターが減った");
        }
        if (((item->kind == ITEM_RTE) || (item->kind == ITEM_KEY)) && accepted &&
            (item->stored != judged->counter))
        {
            Violation("F-3", "カウンターを保存する前に、中身を渡した");
        }
        const uint8_t sent = (item->kind == ITEM_TX) ? IndexOfCanId(item->id, true) : BSW_MAX_MESSAGES;

        if ((sent < BSW_MAX_MESSAGES) && (Bsw_Messages[sent].role == BSW_ROLE_COMMAND))
        {
            uint8_t payload[BSW_MAX_PAYLOAD];

            if (!((role == BSW_ROLE_CHALLENGE) && (CommandOf(judged->index) == sent) && IsWaiting(sent)))
            {
                Violation("F-5", "頼んでいない・期限の切れた・使い終わった問いに答えた");
            }
            else if (!Unseal(sent, ModelKey(Bsw_Messages[sent].keyId), judged->payload, item->data, payload))
            {
                Violation("F-5", "届いた問いと違う値で答えた");
            }
            else
            {
                /* 決まりどおり */
            }
        }
        if (item->kind == ITEM_KEY)
        {
            if (!((role == BSW_ROLE_KEY_UPDATE) && IsUpdateValid(judged->payload) &&
                  (item->id == UnlockKeyId) &&
                  (memcmp(item->data, &judged->payload[8], CSM_KEY_LENGTH) == 0)))
            {
                Violation("F-6", "決まりと違う中身で、鍵を保存しようとした");
            }
            if (Model.motion != BSWM_MOTION_STOPPED)
            {
                Violation("F-6", "停車中でないのに、鍵を保存しようとした");
            }
            keyStored = item->ok;
        }
        if ((item->kind == ITEM_TX) &&
            (item->id == Bsw_Messages[Bsw_Messages[UpdateIndex].statusIndex].canId) && !keyStored)
        {
            Violation("F-6", "鍵を保存していないのに、返事をした");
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
        InputDigest = (InputDigest ^ bytes[i]) * 0x100000001B3U;
    }
}

static void CheckAfter(void)
{
    CheckSentCounters();
    if (!Csm_IsKeyEqual(UnlockKeyId, Model.unlockKey))
    {
        Violation("F-6", "使っている鍵が、替わるはずのないときに替わった（か、替わっていない）");
    }
    if ((!Csm_IsKeyEqual(UpdateKeyId, UpdateKey)) || (!Csm_IsKeyEqual(SpeedKeyId, SpeedKey)))
    {
        Violation("F-6", "替えられないはずの鍵が替わった");
    }
    if (memcmp(StoredUnlockKey, Model.unlockKey, CSM_KEY_LENGTH) != 0)
    {
        Violation("F-6", "保存した鍵が、使うはずの鍵と違う");
    }
    if ((Actual.count != Expected.count) || (Actual.count > MAX_ITEMS))
    {
        Violation("F-7", "起きたことの数が違う");
    }
    for (uint32_t i = 0U; (i < Actual.count) && (i < MAX_ITEMS); i++)
    {
        const Item *const item = &Actual.items[i];

        if ((i < Expected.count) && !IsSame(item, &Expected.items[i]))
        {
            Violation("F-7", "起きたことが違う");
        }
        Mix(item->event, strlen(item->event));
        Mix(&item->id, sizeof(item->id));
        Mix(&item->value, sizeof(item->value));
        Mix(item->data, sizeof(item->data));
    }
    if (Trace)
    {
        PrintList("起きたこと", &Actual);
    }
    Actual.count = 0U;
    Expected.count = 0U;
    FailCounter = FailKey = FailRandom = FailTx = false;
}

/* ---- 操作：フレームを作る ---- */
static struct canfd_frame Stash[SLOTS];
static bool StashValid[SLOTS];
static uint32_t StashCount;

static const uint8_t *ChooseKey(uint8_t index)
{
    const uint8_t choice = TakeByte();
    const uint8_t *key = ModelKey(Bsw_Messages[index].keyId);

    if (choice >= 245U)
    {
        key = PeerKey;
    }
    else if (choice >= 240U)
    {
        key = UpdateKey;
    }
    else if (choice >= 235U)
    {
        key = SpeedKey;
    }
    else if (choice >= 225U)
    {
        key = Model.unlockKey;
    }
    else if (choice >= 200U)
    {
        key = Model.previousKey;
    }
    else
    {
        /* 正しい鍵 */
    }
    return key;
}

static uint64_t ChooseCounter(uint8_t index)
{
    const uint8_t choice = TakeByte();
    const uint64_t last = Model.counter[index];
    uint64_t counter = last + 1U;

    if (choice >= 250U)
    {
        counter = TakeNumber(8U);
    }
    else if (choice >= 245U)
    {
        counter = UINT64_MAX;
    }
    else if (choice >= 235U)
    {
        counter = last + COUNTER_RESERVE;
    }
    else if (choice >= 215U)
    {
        counter = last + 1U + TakeByte();
    }
    else if (choice >= 205U)
    {
        counter = last - 1U;
    }
    else if (choice >= 195U)
    {
        counter = last;
    }
    else
    {
        /* 次の値 */
    }
    return counter;
}

static void ChooseUpdatePayload(uint8_t *payload)
{
    const uint8_t choice = TakeByte();

    payload[0] = UnlockKeyId;
    Derive(&payload[8], CSM_KEY_LENGTH, KIND_NEW_KEY, TakeByte());
    if (choice >= 245U)
    {
        (void)memcpy(&payload[8], Model.previousKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 237U)
    {
        (void)memcpy(&payload[8], UpdateKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 230U)
    {
        (void)memcpy(&payload[8], SpeedKey, CSM_KEY_LENGTH);
    }
    else if (choice >= 215U)
    {
        payload[1U + (TakeByte() % 7U)] = TakeByte();
    }
    else if (choice >= 200U)
    {
        payload[0] = TakeByte();
    }
    else
    {
        /* 決まりどおり */
    }
}

static void ChoosePayload(uint8_t index, uint8_t *payload)
{
    const Bsw_MessageRole role = Bsw_Messages[index].role;

    if (role == BSW_ROLE_KEY_UPDATE)
    {
        ChooseUpdatePayload(payload);
    }
    else if ((role == BSW_ROLE_COMMAND) || (role == BSW_ROLE_START))
    {
        const uint8_t choice = TakeByte();

        payload[0] = (role == BSW_ROLE_COMMAND) ? 1U : 0U;
        if ((choice >= 120U) && (choice < 200U) && IsSpeed(index))
        {
            payload[0] = (uint8_t)(249U + (TakeByte() % 7U)); /* 範囲の境目（249〜255） */
        }
        else if (choice >= 200U)
        {
            payload[choice % 8U] = TakeByte();
        }
        else
        {
            /* 決まりどおり */
        }
    }
    else
    {
        Derive(payload, Bsw_Messages[index].payloadLength, KIND_FILL, TakeByte());
    }
}

/* 問いを使う要求だけ。NULL は、問いを認証の計算に含めない */
static const uint8_t *ChooseChallenge(uint8_t command, uint8_t *space)
{
    const uint8_t choice = TakeByte();
    const uint8_t *challenge = Model.exchange[command].issuedValue;

    (void)memset(space, 0, CHALLENGE_LENGTH);
    if (choice >= 245U)
    {
        Derive(space, CHALLENGE_LENGTH, KIND_FILL, TakeByte());
        challenge = space;
    }
    else if (choice >= 235U)
    {
        challenge = NULL;
    }
    else if (choice >= 220U)
    {
        challenge = space;
    }
    else if (choice >= 200U)
    {
        challenge = Model.exchange[command].previousValue;
    }
    else if (choice >= 185U)
    {
        challenge = Model.exchange[Commands[choice % CommandCount]].issuedValue; /* ほかの組の問い */
    }
    else
    {
        /* 今の（使い終わったものも含む）問い */
    }
    return challenge;
}

static void BuildFrame(Incoming *incoming)
{
    const uint8_t choice = TakeByte();
    const uint8_t command = Commands[choice % CommandCount];
    uint8_t index = IsSender ? Bsw_Messages[command].challengeIndex : Bsw_Messages[command].startIndex;
    uint8_t payload[BSW_MAX_PAYLOAD] = {0};
    uint8_t space[CHALLENGE_LENGTH];
    const uint8_t *challenge = NULL;

    if (choice >= 210U)
    {
        index = choice % Bsw_MessageCount;
    }
    else if (choice >= 150U)
    {
        index = UpdateIndex;
    }
    else if ((!IsSender) && Model.exchange[command].issued)
    {
        index = command;
    }
    else
    {
        /* やり取りの次のフレーム */
    }
    const uint8_t *const key = ChooseKey(index);
    const uint64_t counter = ChooseCounter(index);

    ChoosePayload(index, payload);
    if (Bsw_Messages[index].role == BSW_ROLE_COMMAND)
    {
        challenge = ChooseChallenge(index, space);
    }
    incoming->frame.can_id = Bsw_Messages[index].canId;
    incoming->frame.len = (uint8_t)(SECPDU_OVERHEAD + Bsw_Messages[index].payloadLength);
    Seal(index, key, counter, challenge, payload, incoming->frame.data);
}

static void BreakFrame(Incoming *incoming)
{
    struct canfd_frame *const frame = &incoming->frame;
    const uint8_t choice = TakeByte();
    const uint8_t value = TakeByte();

    switch (choice % 8U)
    {
        case 0U:
            frame->len = value; /* 長さの欄だけを変える */
            break;
        case 1U:
            frame->can_id |= CAN_EFF_FLAG;
            break;
        case 2U:
            frame->can_id |= ((value % 2U) == 0U) ? CAN_RTR_FLAG : CAN_ERR_FLAG;
            break;
        case 3U:
            frame->can_id = Bsw_Messages[value % Bsw_MessageCount].canId;
            break;
        case 4U:
            incoming->size = ((value % 4U) == 0U) ? (ssize_t)CAN_MTU : (ssize_t)(value % (CANFD_MTU + 1U));
            break;
        default:
            frame->data[value % 64U] ^= (uint8_t)(1U << (choice >> 5U));
            break;
    }
}

static void RawFrame(Incoming *incoming)
{
    const uint8_t shape = TakeByte();
    const uint8_t id = TakeByte();

    incoming->frame.can_id =
        (id < 192U) ? Bsw_Messages[id % Bsw_MessageCount].canId : (uint32_t)TakeNumber(4U);
    incoming->frame.len = (shape < 128U) ? (uint8_t)((shape % 2U) == 0U ? 32U : 48U) : TakeByte();
    if (shape >= 240U)
    {
        incoming->size = (ssize_t)(TakeByte() % (CANFD_MTU + 1U));
    }
    for (uint32_t i = 0U; (i < incoming->frame.len) && (i < CANFD_MAX_DLEN); i++)
    {
        incoming->frame.data[i] = TakeByte();
    }
}

static void ChooseFailure(uint8_t choice)
{
    FailCounter = (choice >= 208U) && (choice < 220U);
    FailKey = (choice >= 220U) && (choice < 232U);
    FailRandom = (choice >= 232U) && (choice < 244U);
    FailTx = (choice >= 244U);
}

enum
{
    OP_RAW,
    OP_BUILD_FIRST,
    OP_BUILD_LAST = 6,
    OP_BREAK,
    OP_REPLAY,
    OP_STASH,
    OP_UNSTASH,
    OP_TIME_FIRST,
    OP_TIME_LAST,
    OP_RESTART,
    OP_READ_ERROR,
    OP_KEY,
    OP_MOTION,
    OP_COUNT
};

static uint32_t OpsLeft;
static int ReadError; /* この周期の受信の読み取りの失敗（0 なら、届いていない） */
static bool HasFirst; /* 周期の最初のフレームを Current に作ってある */
static bool HasNext;  /* 同じ周期に、次のフレームも届く */
static bool InFlight;
static Incoming Current;

/* フレームの操作なら、Current に作って true */
static bool MakeFrame(uint8_t op)
{
    bool made = true;

    (void)memset(&Current, 0, sizeof(Current));
    Current.size = (ssize_t)CANFD_MTU;
    if (op == OP_RAW)
    {
        RawFrame(&Current);
    }
    else if (op <= OP_BUILD_LAST)
    {
        BuildFrame(&Current);
    }
    else if (op == OP_BREAK)
    {
        BuildFrame(&Current);
        BreakFrame(&Current);
    }
    else if ((op == OP_REPLAY) && (AcceptedCount > 0U))
    {
        const uint32_t kept = (AcceptedCount < SLOTS) ? AcceptedCount : SLOTS;

        Current.frame = Accepted[TakeByte() % kept];
        Current.origin = FROM_REPLAY;
    }
    else if ((op == OP_UNSTASH) && (StashCount > 0U))
    {
        const uint32_t kept = (StashCount < SLOTS) ? StashCount : SLOTS;

        const uint32_t slot = TakeByte() % kept;

        Current.frame = Stash[slot];
        Current.wasValid = StashValid[slot];
        Current.origin = FROM_STASH;
    }
    else
    {
        made = false;
    }
    if (made)
    {
        const uint8_t choice = TakeByte();

        ChooseFailure(choice);
        HasNext = ((choice % 8U) == 7U);
        FrameCount++;
    }
    return made;
}

static void FinishFrame(void)
{
    if (InFlight)
    {
        const Judgement judged = Judge(&Current);

        InFlight = false;
        if (Trace)
        {
            (void)fprintf(stderr, "frame id=0x%x len=%u verdict=%d\n", Current.frame.can_id,
                          Current.frame.len, (int)judged.verdict);
        }
        CheckBefore(&judged);
        ExpectFrame(&Current, &judged);
        CheckAfter();
    }
}

/* ---- 偽物：CAN の口 ---- */
int Fuzz_Socket(int domain, int type, int protocol)
{
    (void)domain;
    (void)type;
    (void)protocol;
    return FAKE_SOCKET;
}

int Fuzz_Setsockopt(int fd, int level, int name, const void *value, socklen_t length)
{
    (void)fd;
    (void)level;
    (void)name;
    (void)value;
    (void)length;
    return 0;
}

int Fuzz_Ioctl(int fd, unsigned long request, ...)
{
    (void)fd;
    (void)request;
    return 0;
}

int Fuzz_Bind(int fd, const struct sockaddr *address, socklen_t length)
{
    (void)fd;
    (void)address;
    (void)length;
    return 0;
}

int Fuzz_Close(int fd)
{
    (void)fd;
    return 0;
}

/* 受信の処理へ渡すフレームを、C と Rust の解析に入れて比べる */
static void CompareParsers(const struct canfd_frame *frame)
{
    const uint8_t length = (frame->len < CANFD_MAX_DLEN) ? frame->len : CANFD_MAX_DLEN;
    uint8_t *const exact =
        malloc((length > 0U) ? length : 1U); /* 長さちょうど。範囲外を読めば ASan が止める */
    SecPdu_ParseEntry table[BSW_MAX_MESSAGES] = {0};
    SecPdu_ParseResult c = {0};
    SecPdu_ParseResult rust = {0};

    if (exact == NULL)
    {
        abort();
    }
    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
    {
        table[i].canId = Bsw_Messages[i].canId;
        table[i].payloadLength = Bsw_Messages[i].payloadLength;
        table[i].isTx = Bsw_Messages[i].isTx;
    }
    (void)memcpy(exact, frame->data, length);
    SecPdu_Parse(table, Bsw_MessageCount, frame->can_id, exact, length, &c);
    Rust_Parse(table, Bsw_MessageCount, frame->can_id, exact, length, &rust);
    free(exact);
    if ((c.status != rust.status) || (c.messageIndex != rust.messageIndex) || (c.counter != rust.counter))
    {
        Violation("C-RUST", "C と Rust の解析の結果が違う");
    }
}

/* 次に読みに来たら、前のフレームの処理は終わっている。そこで照らし合わせる */
ssize_t Fuzz_Read(int fd, void *buffer, size_t size)
{
    bool ready = false;
    ssize_t result = -1;

    (void)fd;
    if (HasFirst)
    {
        HasFirst = false;
        ready = true;
    }
    else
    {
        const bool next = HasNext;

        HasNext = false;
        FinishFrame();
        if (next && (OpsLeft > 0U) && (InputLeft > 0U) && !Abandoned)
        {
            OpsLeft--;
            ready = MakeFrame(TakeByte() % (OP_BREAK + 1U));
        }
    }
    if (ready)
    {
        InFlight = true;
        if (size < sizeof(Current.frame))
        {
            abort(); /* 受け手の置き場が足りない */
        }
        /* ほかの決まりだけを見るときは比べない（先に見つけて、その決まりの確かめを隠すため） */
        if ((OnlyRule == NULL) || (strcmp(OnlyRule, "C-RUST") == 0))
        {
            CompareParsers(&Current.frame);
        }
        (void)memcpy(buffer, &Current.frame, sizeof(Current.frame));
        result = Current.size;
        errno = EAGAIN;
    }
    else
    {
        errno = (ReadError != 0) ? ReadError : EAGAIN;
    }
    return result;
}

ssize_t Fuzz_Write(int fd, const void *buffer, size_t size)
{
    const struct canfd_frame *const frame = buffer;
    Item *const item = Add(&Actual, ITEM_TX);
    const uint8_t index = IndexOfCanId(frame->can_id, true);

    item->id = frame->can_id;
    item->length = frame->len;
    item->ok = (fd == FAKE_SOCKET) && (size == CANFD_MTU) && (!FailTx);
    item->stored = (index < BSW_MAX_MESSAGES) ? Stored[index] : 0U;
    (void)memcpy(item->data, frame->data, sizeof(item->data));
    return item->ok ? (ssize_t)size : -1;
}

/* ---- 操作の実行 ---- */

/* 本物（EcuM.c）と同じ順番：時計 → SecPdu → CanIf → Challenge */
static void RunCycle(void)
{
    Tick++;
    Model.open = true;     /* 閉じていれば、CanIf が開き直す */
    SecPdu_MainFunction(); /* 保存はその場で終わるので、渡し残しはない */
    CanIf_MainFunction();
    FinishFrame();
    HasNext = false;
    if ((ReadError != 0) && (ReadError != EINTR))
    {
        if (!Model.readFailed)
        {
            ExpectEvent("CAN_READ_FAILED", INTERFACE);
        }
        Model.readFailed = true;
        Model.open = (ReadError != ENODEV);
    }
    else
    {
        Model.readFailed = false;
    }
    ReadError = 0;
    CheckBefore(NULL);
    CheckAfter();

    Challenge_MainFunction();
    CheckBefore(NULL);
    for (uint8_t i = 0U; i < CommandCount; i++)
    {
        if (Model.exchange[Commands[i]].waiting && !IsWaiting(Commands[i]))
        {
            Model.exchange[Commands[i]].waiting = false;
            ExpectEvent("CHALLENGE_TIMEOUT", Bsw_Messages[Commands[i]].name);
        }
    }
    CheckAfter();
}

/* SWC が送る：キーの操作か、車速 */
static void Transmit(void)
{
    const uint8_t zero[CHALLENGE_LENGTH] = {0};
    const uint8_t choice = TakeByte();
    const uint8_t command = Commands[choice % CommandCount];
    Exchange *const exchange = &Model.exchange[command];
    uint8_t payload[BSW_MAX_PAYLOAD] = {IsSpeed(command) ? choice : 1U};

    ChooseFailure(choice);
    (void)SecPdu_Transmit(command, payload);
    CheckBefore(NULL);
    exchange->waiting = ExpectSend(Bsw_Messages[command].startIndex, zero, NULL);
    exchange->waitingTick = Tick;
    (void)memcpy(exchange->waitingPayload, payload, sizeof(payload));
    SawBoth(IsWaiting, "BOTH_WAITING");
    CheckAfter();
}

/* SWC が車の状態を知らせる。決まりにない値は「分からない」になるはず */
static void ReportMotion(uint8_t motion)
{
    BswM_SetVehicleMotion(motion);
    Model.motion = (motion <= BSWM_MOTION_STOPPED) ? motion : BSWM_MOTION_UNKNOWN;
}

/* 保存した値だけを残して、起動し直す */
static void Start(void)
{
    uint8_t first;
    uint8_t second;

    /* EcuM_Run と同じ順番 */
    BswM_Init();
    Model.motion = BSWM_MOTION_UNKNOWN;
    if ((Csm_Init() != E_OK) || (KeyM_Init(&first, &second) != E_OK) || (SecPdu_Init() != E_OK) ||
        (CanIf_Init(INTERFACE) != E_OK))
    {
        Violation("F-7", "起動しない");
    }
    Tick = StartTick;
    for (uint8_t i = 0U; i < CommandCount; i++)
    {
        Model.exchange[Commands[i]].issued = false;
        Model.exchange[Commands[i]].waiting = false;
    }
    Model.open = true;
    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
    {
        Model.counter[i] = Model.stored[i];
        Model.reserved[i] = Model.stored[i];
        if (Bsw_Messages[i].isTx && (Model.stored[i] <= (UINT64_MAX - COUNTER_RESERVE)))
        {
            Model.reserved[i] = Model.counter[i] + COUNTER_RESERVE;
            (void)ExpectStore(i, Model.reserved[i]);
        }
        else if (!Model.exists[i])
        {
            (void)ExpectStore(i, 0U);
        }
        else
        {
            /* 受け手の値がある。または、使い切っている */
        }
    }
    CheckBefore(NULL);
    CheckAfter();
}

static void Reset(void)
{
    static const uint64_t Edges[] = {UINT64_MAX - COUNTER_RESERVE - 1U, UINT64_MAX - COUNTER_RESERVE,
                                     UINT64_MAX - COUNTER_RESERVE + 1U, UINT64_MAX - 1U, UINT64_MAX};
    const uint8_t clock = TakeByte();
    const uint8_t edge = TakeByte();
    const uint8_t motion = TakeByte();

    (void)memset(&Model, 0, sizeof(Model));
    (void)memset(Stored, 0, sizeof(Stored));
    (void)memset(HasStored, 0, sizeof(HasStored));
    Actual.count = Expected.count = 0U;
    NonceCount = AcceptedCount = StashCount = RandomCalls = 0U;
    FailCounter = FailKey = FailRandom = FailTx = false;
    HasFirst = HasNext = InFlight = Abandoned = false;
    ReadError = 0;
    OpsLeft = MAX_OPS;
    InputDigest = 0xCBF29CE484222325U;

    Derive(StoredUnlockKey, CSM_KEY_LENGTH, KIND_UNLOCK_KEY, 0U);
    (void)memcpy(Model.unlockKey, StoredUnlockKey, CSM_KEY_LENGTH);
    (void)memcpy(Model.previousKey, StoredUnlockKey, CSM_KEY_LENGTH);
    StartTick = (clock >= 192U) ? (UINT32_MAX - (clock % 32U)) : 0U; /* 時計の値が一周する境目も試す */
    if (edge >= 200U)
    {
        const uint8_t index = edge % Bsw_MessageCount;

        Stored[index] = Edges[TakeByte() % (sizeof(Edges) / sizeof(Edges[0]))];
        HasStored[index] = true;
        Model.stored[index] = Stored[index];
        Model.exists[index] = true;
    }
    Start();
    CanIf_MainFunction(); /* 前の入力で口が止まったままなら、戻す */
    if (motion < 208U)
    {
        ReportMotion(BSWM_MOTION_STOPPED); /* 多くの入力では、鍵の更新の奥まで進ませる */
    }
}

static void RunInput(const uint8_t *data, size_t size)
{
    Input = data;
    InputLeft = size;
    Reset();
    while ((OpsLeft > 0U) && (InputLeft > 0U) && !Abandoned)
    {
        const uint8_t op = TakeByte() % OP_COUNT;

        OpsLeft--;
        if (op == OP_STASH)
        {
            Incoming made = {.size = (ssize_t)CANFD_MTU};

            BuildFrame(&made);
            Stash[StashCount % SLOTS] = made.frame;
            StashValid[StashCount % SLOTS] = (Judge(&made).verdict == ACCEPT);
            StashCount++;
        }
        else if ((op == OP_TIME_FIRST) || (op == OP_TIME_LAST))
        {
            const uint8_t choice = TakeByte();
            const uint32_t cycles = (choice < 128U) ? (choice % 4U) : (choice % 31U);

            for (uint32_t i = 0U; (i < cycles) && !Abandoned; i++)
            {
                RunCycle();
            }
        }
        else if (op == OP_RESTART)
        {
            Start();
            Saw("RESTART");
        }
        else if (op == OP_READ_ERROR)
        {
            static const int Errors[] = {ENODEV, ENETDOWN, EINTR, EIO};

            ReadError = Errors[TakeByte() % (sizeof(Errors) / sizeof(Errors[0]))];
            RunCycle();
        }
        else if (op == OP_MOTION)
        {
            const uint8_t choice = TakeByte();

            ReportMotion((choice < 224U) ? (choice % 3U) : choice);
        }
        else if ((op == OP_KEY) && IsSender)
        {
            Transmit();
        }
        else
        {
            HasFirst = MakeFrame((op == OP_KEY) ? (uint8_t)OP_BUILD_FIRST : op);
            RunCycle();
        }
    }
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    for (uint8_t i = 0U; i < Bsw_MessageCount; i++)
    {
        if (Bsw_Messages[i].role == BSW_ROLE_COMMAND)
        {
            Commands[CommandCount] = i;
            CommandCount++;
            IsSender = Bsw_Messages[i].isTx;
        }
        if (Bsw_Messages[i].role == BSW_ROLE_KEY_UPDATE)
        {
            UpdateIndex = i;
        }
        if (IsSpeed(i))
        {
            SpeedKeyId = Bsw_Messages[i].keyId;
        }
    }
    UnlockKeyId = Bsw_Messages[UpdateIndex].targetKeyId;
    UpdateKeyId = Bsw_Messages[UpdateIndex].keyId;
    Derive(UpdateKey, CSM_KEY_LENGTH, KIND_UPDATE_KEY, 0U);
    Derive(SpeedKey, CSM_KEY_LENGTH, KIND_SPEED_KEY, 0U);
    Derive(PeerKey, CSM_KEY_LENGTH, KIND_PEER_KEY, 0U);
    OnlyRule = getenv("FUZZ_ONLY");
    Trace = (getenv("FUZZ_TRACE") != NULL);
    (void)atexit(PrintSummary);
    return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    RunInput(data, size);
    Digest = (Digest ^ InputDigest) * 0x100000001B3U;
    if (((InputCount % RERUN_EVERY) == 0U) && !Abandoned)
    {
        /* 前の入力の影響が残っていれば、同じ入力でも結果が変わる */
        const uint64_t first = InputDigest;

        RunInput(data, size);
        if (InputDigest != first)
        {
            Violation("R-1", "同じ入力を2回流したら、結果が違った");
        }
    }
    InputCount++;
    return 0;
}

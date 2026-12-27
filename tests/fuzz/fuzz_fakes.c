/* 代役：不揮発メモリー・乱数・時計・CAN の口。ECU が呼んだことを Fuzz_Actual に記録する */
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Crypto.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "IoHwAb.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu_Parse.h"
#include "Std_Types.h"
#include "fuzz.h"
#include "fuzz_swc.h"
#include "rust_parse.h"

int Fuzz_Socket(int domain, int type, int protocol);
int Fuzz_Setsockopt(int fd, int level, int name, const void *value, socklen_t length);
int Fuzz_Ioctl(int fd, unsigned long request, ...);
int Fuzz_Bind(int fd, const struct sockaddr *address, socklen_t length);
int Fuzz_Close(int fd);
ssize_t Fuzz_Read(int fd, void *buffer, size_t size);
ssize_t Fuzz_Write(int fd, const void *buffer, size_t size);

/* SWC は範囲の外。生成した設定が名前を使うので、空の関数を置く */
void KeyReceiver_Step(void);
void SpeedSender_Step(void);
void SpeedSender_ReportMotion(void);
void SmartUnlock_Step(void);

uint32_t Fuzz_Tick;
uint32_t Fuzz_StartTick;
uint32_t Fuzz_RandomCalls;
bool Fuzz_FailCounter, Fuzz_FailKey, Fuzz_FailRandom, Fuzz_FailTx;
bool Fuzz_HasStored[BSW_MAX_MESSAGES];
uint64_t Fuzz_Stored[BSW_MAX_MESSAGES];
uint8_t Fuzz_StoredUnlockKey[CSM_KEY_LENGTH];
uint8_t Fuzz_UpdateKey[CSM_KEY_LENGTH];
uint8_t Fuzz_SpeedKey[CSM_KEY_LENGTH];
uint8_t Fuzz_PeerKey[CSM_KEY_LENGTH];
Save Fuzz_Saves[BSW_MAX_MESSAGES];
uint32_t Fuzz_SaveDelay[BSW_MAX_MESSAGES];
bool Fuzz_SaveFails[BSW_MAX_MESSAGES];
uint8_t Fuzz_LateFailure;
bool Fuzz_InFlight;
uint8_t Fuzz_Commands[BSW_MAX_MESSAGES];
uint8_t Fuzz_CommandCount;
uint8_t Fuzz_UpdateIndex;
uint8_t Fuzz_UnlockKeyId;
uint8_t Fuzz_UpdateKeyId;
uint8_t Fuzz_SpeedKeyId;
uint8_t Fuzz_SpeedIndex;
bool Fuzz_IsSender;
bool Fuzz_UseSwc;

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    const uint8_t index = Fuzz_IndexOfDataId(blockId);
    Std_ReturnType result = E_NOT_OK;

    if (index < BSW_MAX_MESSAGES)
    {
        *value = Fuzz_Stored[index];
        result = Fuzz_HasStored[index] ? E_OK : E_NO_DATA;
    }
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    const uint8_t index = Fuzz_IndexOfDataId(blockId);
    Item *const item = Fuzz_Add(&Fuzz_Actual, ITEM_COUNTER);

    item->id = blockId;
    item->value = value;
    item->length = 1U;
    item->ok = (!Fuzz_FailCounter) && (index < BSW_MAX_MESSAGES);
    if (index < BSW_MAX_MESSAGES)
    {
        item->stored = Fuzz_Stored[index];
    }
    if (item->ok)
    {
        Fuzz_Stored[index] = value;
        Fuzz_HasStored[index] = true;
    }
    return item->ok ? E_OK : E_NOT_OK;
}

uint64_t Fuzz_LastUnlock;
uint64_t Fuzz_LastSpeed;

static void Settle(uint8_t index)
{
    Save *const save = &Fuzz_Saves[index];

    save->status = save->fails ? NVM_FAILED : NVM_DONE;
    if (!save->fails)
    {
        Fuzz_Stored[index] = save->value;
        Fuzz_HasStored[index] = true;
    }
    else if (save->own && Fuzz_IsSpeed(index))
    {
        for (uint32_t i = 0U; i < Fuzz_Speeds.count; i++)
        {
            Fuzz_Speeds.items[i].failed =
                Fuzz_Speeds.items[i].failed || (Fuzz_Speeds.items[i].counter == save->value);
        }
    }
    else
    {
        /* 失敗した。前の値が残る */
    }
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    const uint8_t index = Fuzz_IndexOfDataId(blockId);
    Item *const item = Fuzz_Add(&Fuzz_Actual, ITEM_COUNTER);

    item->id = blockId;
    item->value = value;
    item->length = both ? 1U : 0U;
    if (index < BSW_MAX_MESSAGES)
    {
        Save *const save = &Fuzz_Saves[index];

        item->stored = Fuzz_Stored[index];
        item->ok = (save->status != NVM_BUSY); /* 途中の保存に重ねて頼むと、本物は受けない */
        if (item->ok)
        {
            save->status = NVM_BUSY;
            save->value = value;
            save->left = Fuzz_SaveDelay[index];
            save->fails = Fuzz_SaveFails[index] || Fuzz_FailCounter;
            save->own = Fuzz_InFlight;
            if (save->left == 0U)
            {
                Settle(index);
            }
        }
    }
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    const uint8_t index = Fuzz_IndexOfDataId(blockId);

    return (index < BSW_MAX_MESSAGES) ? Fuzz_Saves[index].status : NVM_FAILED;
}

/* 周期の始め：時間がたった保存を終わらせる */
void Fuzz_AdvanceSaves(void)
{
    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (Fuzz_Saves[i].status == NVM_BUSY)
        {
            Fuzz_Saves[i].left--;
            if (Fuzz_Saves[i].left == 0U)
            {
                Settle(i);
            }
        }
    }
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result = E_OK;

    if (keyId == Fuzz_UnlockKeyId)
    {
        (void)memcpy(key, Fuzz_StoredUnlockKey, CSM_KEY_LENGTH);
    }
    else if (keyId == Fuzz_UpdateKeyId)
    {
        (void)memcpy(key, Fuzz_UpdateKey, CSM_KEY_LENGTH);
    }
    else if (keyId == Fuzz_SpeedKeyId)
    {
        (void)memcpy(key, Fuzz_SpeedKey, CSM_KEY_LENGTH);
    }
    else
    {
        result = E_NOT_OK;
    }
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Item *const item = Fuzz_Add(&Fuzz_Actual, ITEM_KEY);

    item->id = keyId;
    item->ok = !Fuzz_FailKey;
    item->length = CSM_KEY_LENGTH;
    item->stored = Fuzz_Stored[Fuzz_UpdateIndex];
    (void)memcpy(item->data, key, CSM_KEY_LENGTH);
    if (item->ok && (keyId == Fuzz_UnlockKeyId))
    {
        (void)memcpy(Fuzz_StoredUnlockKey, key, CSM_KEY_LENGTH);
    }
    return item->ok ? E_OK : E_NOT_OK;
}

Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length)
{
    Std_ReturnType result = E_NOT_OK;

    if ((!Fuzz_FailRandom) && (length == CHALLENGE_LENGTH))
    {
        Fuzz_RandomCalls++; /* 呼ぶたびに違う値 */
        Fuzz_Derive(output, CHALLENGE_LENGTH, KIND_RANDOM, Fuzz_RandomCalls);
        result = E_OK;
    }
    return result;
}

uint32_t Os_GetTick(void)
{
    return Fuzz_Tick;
}

void Dem_Report(const char *event, const char *source)
{
    Item *const item = Fuzz_Add(&Fuzz_Actual, ITEM_EVENT);

    item->event = event;
    item->source = source;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Item *const item = Fuzz_Add(&Fuzz_Actual, ITEM_RTE);

    item->id = messageIndex;
    item->length = Bsw_Messages[messageIndex].payloadLength;
    item->stored = Fuzz_Stored[messageIndex];
    (void)memcpy(item->data, payload, item->length);
    if ((!Fuzz_IsSpeed(messageIndex)) && (payload[0] == 1U))
    {
        Fuzz_LastUnlock = Fuzz_Stored[messageIndex];
    }
    if (Fuzz_IsSpeed(messageIndex))
    {
        Fuzz_LastSpeed = Fuzz_Stored[messageIndex];
    }
    return Real_Rte_OnMessage(messageIndex, payload);
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    Item *const item = Fuzz_Add(&Fuzz_Actual, ITEM_LOST);

    item->id = messageIndex;
    Real_Rte_OnMessageLost(messageIndex);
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
    SecPdu_ParseEntry entries[BSW_MAX_MESSAGES] = {0};
    const SecPdu_ParseTable table = {.entries = entries, .length = Bsw_Ecu.messageCount};
    const SecPdu_Frame received = {.data = exact, .canId = frame->can_id, .length = length};
    SecPdu_ParseResult c = {0};
    SecPdu_ParseResult rust = {0};

    if (exact == NULL)
    {
        abort();
    }
    for (uint8_t i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        entries[i].canId = Bsw_Messages[i].canId;
        entries[i].payloadLength = Bsw_Messages[i].payloadLength;
        entries[i].isTx = Bsw_Messages[i].isTx;
    }
    (void)memcpy(exact, frame->data, length);
    SecPdu_Parse(table, received, &c);
    Rust_Parse(table, received, &rust);
    free(exact);
    if (!RustParse_IsSame(&c, &rust))
    {
        Fuzz_Violation("C-RUST", "C と Rust の解析の結果が違う");
    }
}

/* 次に読みに来たら、前のフレームの処理は終わっている。そこで照らし合わせる */
ssize_t Fuzz_Read(int fd, void *buffer, size_t size)
{
    bool ready = false;
    ssize_t result = -1;

    (void)fd;
    if (Fuzz_HasFirst)
    {
        Fuzz_HasFirst = false;
        ready = true;
    }
    else
    {
        const bool next = Fuzz_HasNext;

        Fuzz_HasNext = false;
        Fuzz_FinishFrame();
        if (next && (Fuzz_OpsLeft > 0U) && (Fuzz_InputLeft > 0U) && !Fuzz_Abandoned)
        {
            Fuzz_OpsLeft--;
            ready = Fuzz_MakeFrame(Fuzz_TakeByte() % (OP_BREAK + 1U));
        }
    }
    if (ready)
    {
        Fuzz_InFlight = true;
        Fuzz_ChooseFailure(Fuzz_Current.failure);
        if (size < sizeof(Fuzz_Current.frame))
        {
            abort(); /* 受け手の置き場が足りない */
        }
        /* ほかの決まりだけを見るときは比べない（先に見つけて、その決まりの確かめを隠すため） */
        if ((Fuzz_OnlyRule == NULL) || (strcmp(Fuzz_OnlyRule, "C-RUST") == 0))
        {
            CompareParsers(&Fuzz_Current.frame);
        }
        (void)memcpy(buffer, &Fuzz_Current.frame, sizeof(Fuzz_Current.frame));
        result = Fuzz_Current.size;
        errno = EAGAIN;
    }
    else
    {
        errno = (Fuzz_ReadError != 0) ? Fuzz_ReadError : EAGAIN;
    }
    return result;
}

ssize_t Fuzz_Write(int fd, const void *buffer, size_t size)
{
    const struct canfd_frame *const frame = buffer;
    Item *const item = Fuzz_Add(&Fuzz_Actual, ITEM_TX);
    const uint8_t index = Fuzz_IndexOfCanId(frame->can_id, true);

    item->id = frame->can_id;
    item->length = frame->len;
    item->ok = (fd == FAKE_SOCKET) && (size == CANFD_MTU) && (!Fuzz_FailTx);
    item->stored = (index < BSW_MAX_MESSAGES) ? Fuzz_Stored[index] : 0U;
    (void)memcpy(item->data, frame->data, sizeof(item->data));
    return item->ok ? (ssize_t)size : -1;
}

/* 代役：不揮発メモリー・乱数・時計・RTE の入口。ECU が呼んだことを、起きたこととして記録する */
#include <string.h>

#include "Challenge.h"
#include "Crypto.h"
#include "Dem.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "fuzz_check.h"
#include "fuzz_swc.h"

#define REQUEST_UNLOCK (1U)

/* SWC は範囲の外。生成した設定が名前を使うので、空の関数を置く */
void KeyReceiver_Step(void);
void SpeedSender_Step(void);
void SpeedSender_ReportMotion(void);
void SmartUnlock_Step(void);

static void Settle(uint8_t index);
static void StartSave(uint8_t index, uint64_t value);
static const uint8_t *StoredKey(uint8_t keyId);

static World Now;

const World *Fuzz_GetWorld(void)
{
    return &Now;
}

World *Fuzz_EditWorld(void)
{
    return &Now;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    uint8_t index;
    Std_ReturnType result;
    uint8_t given;

    if (value != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    index = Fuzz_IndexOfDataId(blockId);
    result = E_NOT_OK;
    if (index < BSW_MAX_MESSAGES)
    {
        *value = Now.stored[index];
        result = E_NO_DATA;
        if (Now.hasStored[index] == TRUE)
        {
            result = E_OK;
        }
        else
        {
            /* まだ保存していない */
        }
    }
    else
    {
        /* 設定にない番号 */
    }
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    Std_ReturnType result;
    uint8_t index;
    Item *item;

    index = Fuzz_IndexOfDataId(blockId);
    item = Fuzz_AddActual(ITEM_COUNTER);
    item->id = blockId;
    item->value = value;
    item->length = 1U;
    item->ok = FALSE;
    result = E_NOT_OK;
    if (index < BSW_MAX_MESSAGES)
    {
        item->stored = Now.stored[index];
        if (Now.fail.counter == FALSE)
        {
            item->ok = TRUE;
        }
        else
        {
            item->ok = FALSE;
        }
    }
    else
    {
        /* 設定にない番号 */
    }
    if (item->ok == TRUE)
    {
        Now.stored[index] = value;
        Now.hasStored[index] = TRUE;
        result = E_OK;
    }
    else
    {
        /* 保存できない */
    }
    return result;
}

/* 保存が終わった */
static void Settle(uint8_t index)
{
    Save *save;
    uint8_t isSpeed;

    save = &Now.saves[index];
    isSpeed = Fuzz_IsSpeed(index);
    if ((isSpeed == TRUE) && (save->own == TRUE))
    {
        isSpeed = TRUE;
    }
    else
    {
        isSpeed = FALSE;
    }
    if (save->fails == FALSE)
    {
        save->status = NVM_DONE;
        Now.stored[index] = save->value;
        Now.hasStored[index] = TRUE;
    }
    else
    {
        save->status = NVM_FAILED; /* 前の値が残る */
        if (isSpeed == TRUE)
        {
            Fuzz_FailSpeed(save->value);
        }
        else
        {
            /* F-8 は、車速の失敗だけを使う */
        }
    }
}

static void StartSave(uint8_t index, uint64_t value)
{
    Save *save;

    save = &Now.saves[index];
    save->status = NVM_BUSY;
    save->value = value;
    save->waited = 0U;
    save->delay = Now.saveDelay[index];
    if ((Now.saveFails[index] == TRUE) || (Now.fail.counter == TRUE))
    {
        save->fails = TRUE;
    }
    else
    {
        save->fails = FALSE;
    }
    save->own = Now.inFlight;
    if (save->waited >= save->delay)
    {
        Settle(index);
    }
    else
    {
        /* left 周期のあとに終わる */
    }
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, uint8_t both)
{
    uint8_t index;
    Item *item;

    index = Fuzz_IndexOfDataId(blockId);
    item = Fuzz_AddActual(ITEM_COUNTER);
    item->id = blockId;
    item->value = value;
    item->length = (uint8_t)both;
    if (index < BSW_MAX_MESSAGES)
    {
        item->stored = Now.stored[index];
        if (Now.saves[index].status != NVM_BUSY) /* 途中の保存に重ねて頼むと、本物は受けない */
        {
            item->ok = TRUE;
        }
        else
        {
            item->ok = FALSE;
        }
        if (item->ok == TRUE)
        {
            StartSave(index, value);
        }
        else
        {
            /* 受けない */
        }
    }
    else
    {
        /* 設定にない番号 */
    }
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    NvM_Status result;
    uint8_t index;

    index = Fuzz_IndexOfDataId(blockId);
    result = NVM_FAILED;
    if (index < BSW_MAX_MESSAGES)
    {
        result = Now.saves[index].status;
    }
    else
    {
        /* 設定にない番号 */
    }
    return result;
}

void Fuzz_AdvanceSaves(void)
{
    uint8_t i;
    Save *save;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        save = &Now.saves[i];
        if (save->status == NVM_BUSY)
        {
            save->waited++;
            if (save->waited >= save->delay)
            {
                Settle(i);
            }
            else
            {
                /* まだ終わらない */
            }
        }
        else
        {
            /* 頼まれていない */
        }
    }
}

/* 保存してある鍵。なければ NULL */
static const uint8_t *StoredKey(uint8_t keyId)
{
    const FuzzSetup *setup;
    const uint8_t *key;

    setup = Fuzz_GetSetup();
    key = NULL;
    if (keyId == setup->unlockKeyId)
    {
        key = Now.unlockKey;
    }
    else if (keyId == setup->updateKeyId)
    {
        key = setup->updateKey;
    }
    else if (keyId == setup->speedKeyId)
    {
        key = setup->speedKey;
    }
    else
    {
        /* 設定にない番号 */
    }
    return key;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result;
    const uint8_t *stored;
    uint8_t given;

    if (key != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    stored = StoredKey(keyId);
    result = E_NOT_OK;
    if (stored != NULL)
    {
        (void)memcpy(key, stored, CSM_KEY_LENGTH);
        result = E_OK;
    }
    else
    {
        /* 設定にない番号 */
    }
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Std_ReturnType result;
    const FuzzSetup *setup;
    Item *item;
    uint8_t isUnlock;
    uint8_t given;

    if (key != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    item = Fuzz_AddActual(ITEM_KEY);
    item->id = keyId;
    if (Now.fail.keySave == FALSE)
    {
        item->ok = TRUE;
    }
    else
    {
        item->ok = FALSE;
    }
    item->length = CSM_KEY_LENGTH;
    item->stored = Now.stored[setup->updateIndex];
    (void)memcpy(item->data, key, CSM_KEY_LENGTH);
    if ((item->ok == TRUE) && (keyId == setup->unlockKeyId))
    {
        isUnlock = TRUE;
    }
    else
    {
        isUnlock = FALSE;
    }
    result = E_NOT_OK;
    if (item->ok == TRUE)
    {
        result = E_OK;
    }
    else
    {
        /* 保存できない */
    }
    if (isUnlock == TRUE)
    {
        (void)memcpy(Now.unlockKey, key, CSM_KEY_LENGTH);
    }
    else
    {
        /* 保存できないか、別の鍵。別の鍵を頼んだことは、F-6 で見つかる */
    }
    return result;
}

Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length)
{
    Std_ReturnType result;
    uint64_t seed;
    uint8_t works;
    uint8_t given;

    if (output != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    if ((Now.fail.random == FALSE) && (length == CHALLENGE_LENGTH))
    {
        works = TRUE;
    }
    else
    {
        works = FALSE;
    }
    result = E_NOT_OK;
    if (works == TRUE)
    {
        Now.randomCalls = Fuzz_Next(Now.randomCalls); /* 呼ぶたびに違う値 */
        seed = Fuzz_Seed(KIND_RANDOM, Now.randomCalls);
        Fuzz_Derive(output, CHALLENGE_LENGTH, seed);
        result = E_OK;
    }
    else
    {
        /* 乱数を作れない */
    }
    return result;
}

uint32_t Os_GetTick(void)
{
    return Now.tick;
}

void Dem_Report(const char *event, const char *source)
{
    Item *item;
    uint8_t given;

    if ((event != NULL) && (source != NULL))
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    item = Fuzz_AddActual(ITEM_EVENT);
    item->event = event;
    item->source = source;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;
    Item *item;
    uint8_t isSpeed;
    uint8_t given;

    if (payload != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    item = Fuzz_AddActual(ITEM_RTE);
    item->id = messageIndex;
    item->length = Bsw_Messages[messageIndex].payloadLength;
    item->stored = Now.stored[messageIndex];
    (void)memcpy(item->data, payload, item->length);
    isSpeed = Fuzz_IsSpeed(messageIndex);
    if (isSpeed == TRUE)
    {
        Now.lastSpeed = Now.stored[messageIndex];
    }
    else if (payload[0] == REQUEST_UNLOCK)
    {
        Now.lastUnlock = Now.stored[messageIndex];
    }
    else
    {
        /* 解錠でない要求 */
    }
    result = Real_Rte_OnMessage(messageIndex, payload);
    return result;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    Item *item;

    item = Fuzz_AddActual(ITEM_LOST);
    item->id = messageIndex;
    Real_Rte_OnMessageLost(messageIndex);
}

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result;

    (void)ioIndex;
    (void)value;
    result = E_OK;
    return result;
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

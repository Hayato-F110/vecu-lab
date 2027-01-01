/* 代役：不揮発メモリー・乱数・時計・RTE の入口。ECU が呼んだことを、起きたこととして記録する */
#include <string.h>

#include "Dem.h"
#include "IoHwAb.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "fuzz_check.h"
#include "fuzz_swc.h"

#define REQUEST_UNLOCK (1U)
#define REQUEST_AT (0U) /* 中身の中の、要求の値の位置 */

/* SWC は範囲の外。生成した設定が名前を使うので、空の関数を置く */
void KeyReceiver_Step(void);
void SpeedSender_Step(void);
void SpeedSender_ReportMotion(void);
void SmartUnlock_Step(void);

static void Settle(uint8_t index);
static void StartSave(uint8_t index, uint64_t value);

static World Now;

const World *Fuzz_GetWorld(void)
{
    const World *place;

    place = &Now;
    return place;
}

World *Fuzz_EditWorld(void)
{
    World *place;

    place = &Now;
    return place;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    uint8_t index;
    Std_ReturnType result;

    if (value != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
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
    }
    else
    {
        /* 設定にない番号 */
    }
    if ((index < BSW_MAX_MESSAGES) && (Now.fail.counter == FALSE))
    {
        item->ok = TRUE;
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
            save->waited = Fuzz_Next(save->waited);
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

uint32_t Os_GetTick(void)
{
    return Now.tick;
}

void Dem_Report(const char *event, const char *source)
{
    Item *item;

    if ((event != NULL) && (source != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    item = Fuzz_AddActual(ITEM_EVENT);
    item->event = event;
    item->source = source;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;
    Item *item;
    uint8_t isSpeed;

    if (payload != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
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
    else if (payload[REQUEST_AT] == REQUEST_UNLOCK)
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

/* 値は変わらないので、照らし合わせの記録には残さない */
void Rte_OnMessageArrived(uint8_t messageIndex)
{
    Real_Rte_OnMessageArrived(messageIndex);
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

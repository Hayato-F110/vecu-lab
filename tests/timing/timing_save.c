/* 処理時間を測る道具の、カウンターの保存の分。測り方は timing.c */
#include <stddef.h>

#include "Bsw_Cfg.h"
#include "NvM.h"
#include "timing.h"

#define NOT_STARTED (0U)

static uint64_t *FindSaveStart(uint16_t blockId);

/* 型は、本物のヘッダーの宣言から取る（理由は timing.c） */
__typeof__(NvM_RequestCounter) __real_NvM_RequestCounter, __wrap_NvM_RequestCounter;
__typeof__(NvM_GetStatus) __real_NvM_GetStatus, __wrap_NvM_GetStatus;
/* メッセージごとの、保存を頼んだ時刻。0 は、途中の保存がない */
static uint64_t SaveStarts[BSW_MAX_MESSAGES];

/* 番号のメッセージの、始まりの時刻の置き場。なければ NULL */
static uint64_t *FindSaveStart(uint16_t blockId)
{
    uint64_t *found;
    uint32_t i;

    found = NULL;
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (Bsw_Messages[i].dataId == blockId)
        {
            found = &SaveStarts[i];
        }
        else
        {
            /* 別の番号 */
        }
    }
    return found;
}

/* カウンターの保存は、頼んでから、周期の処理が終わりに気づくまで。
 * 書くのは別のプロセスなので、直には測れない */
void __wrap_NvM_RequestCounter(uint16_t blockId, uint64_t value, uint8_t both)
{
    uint64_t start;
    uint64_t *saveStart;

    start = Timing_ReadNow();
    __real_NvM_RequestCounter(blockId, value, both);
    saveStart = FindSaveStart(blockId);
    if (saveStart != NULL)
    {
        *saveStart = start;
    }
    else
    {
        /* 設定にない番号 */
    }
}

NvM_Status __wrap_NvM_GetStatus(uint16_t blockId)
{
    NvM_Status status;
    uint64_t *saveStart;
    uint8_t isDone;

    status = __real_NvM_GetStatus(blockId);
    saveStart = FindSaveStart(blockId);
    if (status == NVM_DONE)
    {
        isDone = TRUE;
    }
    else
    {
        isDone = FALSE;
    }
    if ((saveStart != NULL) && (status != NVM_BUSY) && (*saveStart != NOT_STARTED))
    {
        Timing_Finish((uint32_t)PROBE_SAVE_COUNTER, *saveStart, isDone);
        *saveStart = NOT_STARTED;
    }
    else
    {
        /* 途中か、もう数えた */
    }
    return status;
}

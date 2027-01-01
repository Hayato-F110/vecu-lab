/* 単体テストの代役：頼まれた保存を、その場で終える（手で時計を進めるときの ECU と同じ）。
 * 結果は、テストごとの NvM_WriteCounter が決める */
#include "NvM.h"
#include "Std_Types.h"

static NvM_Status InlineStatus; /* 頼まれる前に読まれることはない */

void NvM_RequestCounter(uint16_t blockId, uint64_t value, uint8_t both)
{
    Std_ReturnType written;

    (void)both;
    written = NvM_WriteCounter(blockId, value);
    if (written == E_OK)
    {
        InlineStatus = NVM_DONE;
    }
    else
    {
        InlineStatus = NVM_FAILED;
    }
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    (void)blockId;
    return InlineStatus;
}

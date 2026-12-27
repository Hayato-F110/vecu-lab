/* 単体テストの代役：頼まれた保存を、その場で終える（手で時計を進めるときの ECU と同じ）。
 * 結果は、テストごとの NvM_WriteCounter が決める */
#include "NvM.h"
#include "Std_Types.h"

static NvM_Status InlineStatus = NVM_FAILED;

void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    (void)both;
    InlineStatus = (NvM_WriteCounter(blockId, value) == E_OK) ? NVM_DONE : NVM_FAILED;
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    (void)blockId;
    return InlineStatus;
}

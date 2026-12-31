/* 保存のプロセスへの頼みごとを組み立てる */
#include "save_request.h"

NvM_SaveRequest Request_Make(uint8_t first, uint8_t count, uint64_t value)
{
    NvM_SaveRequest request;

    request.blockId = REQUEST_BLOCK;
    request.first = first;
    request.count = count;
    request.value = value;
    return request;
}

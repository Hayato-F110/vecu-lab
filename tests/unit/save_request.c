/* 保存のプロセスへの頼みごとを組み立てる */
#include "save_request.h"

#include "unity.h"

NvM_SaveRequest Request_Make(uint8_t first, uint8_t count, uint64_t value)
{
    NvM_SaveRequest request;

    request.blockId = REQUEST_BLOCK;
    request.first = first;
    request.count = count;
    request.value = value;
    return request;
}

NvM_SaveReply Reply_Make(uint16_t blockId, uint8_t written, uint64_t value)
{
    NvM_SaveReply reply;

    reply.blockId = blockId;
    reply.written = written;
    reply.value = value;
    return reply;
}

void Request_ExpectSame(NvM_SaveRequest expected, NvM_SaveRequest actual)
{
    TEST_ASSERT_EQUAL_UINT16(expected.blockId, actual.blockId);
    TEST_ASSERT_EQUAL_UINT8(expected.first, actual.first);
    TEST_ASSERT_EQUAL_UINT8(expected.count, actual.count);
    TEST_ASSERT_EQUAL_UINT64(expected.value, actual.value);
}

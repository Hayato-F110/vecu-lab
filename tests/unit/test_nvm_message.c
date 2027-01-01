/* 保存のプロセスとの、頼みごとと返事のバイトの並べ方の単体テスト（SWR-013） */
#include <stddef.h>
#include <string.h>

#include "NvM_Message.h"
#include "Std_Types.h"
#include "save_request.h"
#include "unity.h"

#define FIRST_AND_COUNT (2U) /* 書き始める欄の番号と、欄の数。1バイトずつ */
#define BLOCK (0x0207U)
#define VALUE (0x1122334455667788ULL)
#define ROOM (16U) /* どちらの長さより長い */
#define BAD_REQUESTS (4U)
#define FIRST_AT (2U) /* 頼みごとの中の、最初に書く欄の番号の位置 */
#define LENGTHS (33U) /* 0〜ROOM の、長さの数 */

static uint8_t IsSame(size_t length, size_t expected);
static void SWR013_request_bytes(void);
static void SWR013_reply_bytes(void);
static void SWR013_broken_request_is_refused(void);

static const uint8_t RequestBytes[NVM_REQUEST_LENGTH] = {0x07U, 0x02U, 0x01U, 0x01U, 0x88U, 0x77U,
                                                         0x66U, 0x55U, 0x44U, 0x33U, 0x22U, 0x11U};
static const uint8_t ReplyBytes[NVM_REPLY_LENGTH] = {0x07U, 0x02U, 0x02U, 0x88U, 0x77U, 0x66U,
                                                     0x55U, 0x44U, 0x33U, 0x22U, 0x11U};
static const NvM_SaveRequest NoRequest = {.blockId = 0U};
static const NvM_SaveReply NoReply = {.blockId = 0U};

void setUp(void)
{
}

void tearDown(void)
{
}

static uint8_t IsSame(size_t length, size_t expected)
{
    uint8_t result;

    if (length == expected)
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

static void SWR013_request_bytes(void)
{
    static NvM_SaveRequest request;
    static uint8_t bytes[ROOM];
    size_t length;
    uint8_t expected;
    uint8_t ok;

    request.blockId = BLOCK;
    request.first = 1U;
    request.count = 1U;
    request.value = VALUE;
    NvMMessage_PackRequest(bytes, request);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(RequestBytes, bytes, NVM_REQUEST_LENGTH);
    for (length = 0U; length < LENGTHS; length++)
    {
        request = NoRequest;
        ok = NvMMessage_UnpackRequest(&request, bytes, length);
        expected = IsSame(length, NVM_REQUEST_LENGTH);
        TEST_ASSERT_EQUAL(expected, ok);
    }
    ok = NvMMessage_UnpackRequest(&request, RequestBytes, NVM_REQUEST_LENGTH);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT16(BLOCK, request.blockId);
    TEST_ASSERT_EQUAL_UINT8(1U, request.first);
    TEST_ASSERT_EQUAL_UINT8(1U, request.count);
    TEST_ASSERT_EQUAL_UINT64(VALUE, request.value);
    request = NoRequest;
    explicit_bzero(bytes, ROOM);
}

static void SWR013_reply_bytes(void)
{
    static NvM_SaveReply reply;
    static uint8_t bytes[ROOM];
    size_t length;
    uint8_t expected;
    uint8_t ok;

    reply.blockId = BLOCK;
    reply.written = BOTH_SLOTS;
    reply.value = VALUE;
    NvMMessage_PackReply(bytes, reply);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(ReplyBytes, bytes, NVM_REPLY_LENGTH);
    for (length = 0U; length < LENGTHS; length++)
    {
        reply = NoReply;
        ok = NvMMessage_UnpackReply(&reply, bytes, length);
        expected = IsSame(length, NVM_REPLY_LENGTH);
        TEST_ASSERT_EQUAL(expected, ok);
    }
    ok = NvMMessage_UnpackReply(&reply, ReplyBytes, NVM_REPLY_LENGTH);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT16(BLOCK, reply.blockId);
    TEST_ASSERT_EQUAL_UINT8(BOTH_SLOTS, reply.written);
    TEST_ASSERT_EQUAL_UINT64(VALUE, reply.value);
    reply = NoReply;
    explicit_bzero(bytes, ROOM);
}

/* 欄は2つ。範囲の外の番号・数で書くと、ファイルの形が壊れる */
static void SWR013_broken_request_is_refused(void)
{
    static const uint8_t wrong[BAD_REQUESTS][FIRST_AND_COUNT] = {{2U, 1U}, {255U, 1U}, {0U, 0U}, {0U, 3U}};
    static NvM_SaveRequest request;
    static uint8_t bytes[NVM_REQUEST_LENGTH];
    uint32_t i;
    uint8_t ok;

    for (i = 0U; i < BAD_REQUESTS; i++)
    {
        (void)memcpy(bytes, RequestBytes, NVM_REQUEST_LENGTH);
        (void)memcpy(&bytes[FIRST_AT], wrong[i], FIRST_AND_COUNT);
        ok = NvMMessage_UnpackRequest(&request, bytes, NVM_REQUEST_LENGTH);
        TEST_ASSERT_FALSE(ok);
    }
    ok = NvMMessage_UnpackRequest(&request, RequestBytes, NVM_REQUEST_LENGTH);
    TEST_ASSERT_TRUE(ok);
    request = NoRequest;
    explicit_bzero(bytes, NVM_REQUEST_LENGTH);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR013_request_bytes);
    RUN_TEST(SWR013_reply_bytes);
    RUN_TEST(SWR013_broken_request_is_refused);
    failed = UNITY_END();
    return failed;
}

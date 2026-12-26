/* 受信フレームの外側の解析（SWR-011・SWR-012 の入口）。
 * 同じ試験を、C（SecPdu_Parse）と Rust（Rust_Parse）に流す。どちらを試すかは、ビルドのときに PARSE で決める
 */
#include <stdlib.h>
#include <string.h>

#include "SecPdu_Parse.h"
#include "unity.h"

#ifndef PARSE
#define PARSE SecPdu_Parse
#endif
void PARSE(const SecPdu_ParseTable *table, const SecPdu_Frame *frame, SecPdu_ParseResult *result);

/* CAN ID の印（Linux の SocketCAN。ID と同じ 32 ビットの上の3ビット） */
#define EXTENDED (0x80000000U)
#define REMOTE (0x40000000U)
#define ERROR_FRAME (0x20000000U)

#define SHORT_LENGTH (32U)
#define LONG_LENGTH (48U)

/* 表の並びの順。受ける・送る・受ける */
#define SHORT_ID (0x100U)
#define OWN_ID (0x101U)
#define LONG_ID (0x102U)
#define SHORT_INDEX (0U)
#define LONG_INDEX (2U)
#define COUNTER_LENGTH (8U)
#define ANY_COUNTER (5U)

static const SecPdu_ParseEntry Table[] = {{.canId = SHORT_ID, .payloadLength = 8U, .isTx = false},
                                          {.canId = OWN_ID, .payloadLength = 8U, .isTx = true},
                                          {.canId = LONG_ID, .payloadLength = 24U, .isTx = false}};

/* 長さちょうどの置き場に入れて渡す。範囲の外を読めば、メモリーの検査（ASan）が止める */
static SecPdu_ParseResult Parse(uint32_t canId, uint8_t length, uint64_t counter)
{
    SecPdu_ParseResult result;
    uint8_t frame[255] = {0};
    uint8_t *const exact = malloc((length > 0U) ? length : 1U);
    const SecPdu_ParseTable table = {.entries = Table, .length = sizeof(Table) / sizeof(Table[0])};
    const SecPdu_Frame given = {.data = exact, .canId = canId, .length = length};

    TEST_ASSERT_NOT_NULL(exact);
    for (uint8_t i = 0U; i < COUNTER_LENGTH; i++)
    {
        /* 上の桁から並べる（docs/standard/02-requirements.md） */
        frame[i] = (uint8_t)(counter >> (8U * (COUNTER_LENGTH - 1U - i)));
    }
    (void)memcpy(exact, frame, length);
    (void)memset(&result, 0xAA, sizeof(result)); /* 書き忘れた欄が、0 に見えないように */
    PARSE(&table, &given, &result);
    free(exact);
    return result;
}

static void Check(uint32_t canId, uint8_t length, uint64_t counter, uint8_t status, uint8_t index)
{
    const SecPdu_ParseResult result = Parse(canId, length, counter);

    TEST_ASSERT_EQUAL_UINT8(status, result.status);
    TEST_ASSERT_EQUAL_UINT8(index, result.messageIndex);
    TEST_ASSERT_EQUAL_UINT64((status == SECPDU_PARSE_OK) ? counter : 0U, result.counter);
}

void setUp(void)
{
}

void tearDown(void)
{
}

static void only_exact_length_is_accepted(void)
{
    for (uint32_t length = 0U; length <= UINT8_MAX; length++)
    {
        Check(SHORT_ID, (uint8_t)length, ANY_COUNTER,
              (length == SHORT_LENGTH) ? SECPDU_PARSE_OK : SECPDU_PARSE_BAD_LENGTH, SHORT_INDEX);
        Check(LONG_ID, (uint8_t)length, ANY_COUNTER,
              (length == LONG_LENGTH) ? SECPDU_PARSE_OK : SECPDU_PARSE_BAD_LENGTH, LONG_INDEX);
    }
}

static void unknown_and_own_ids_are_ignored(void)
{
    const uint32_t ids[] = {0U,
                            SHORT_ID - 1U,
                            OWN_ID, /* 自分が送る側 */
                            LONG_ID + 1U,
                            SHORT_ID | EXTENDED,
                            SHORT_ID | REMOTE,
                            SHORT_ID | ERROR_FRAME,
                            UINT32_MAX};

    for (size_t i = 0U; i < (sizeof(ids) / sizeof(ids[0])); i++)
    {
        Check(ids[i], SHORT_LENGTH, ANY_COUNTER, SECPDU_PARSE_IGNORED, 0U);
    }
}

static void counter_is_big_endian(void)
{
    const uint64_t counters[] = {0U, 1U, 0x0102030405060708U, UINT64_MAX};

    for (size_t i = 0U; i < (sizeof(counters) / sizeof(counters[0])); i++)
    {
        Check(SHORT_ID, SHORT_LENGTH, counters[i], SECPDU_PARSE_OK, SHORT_INDEX);
        Check(LONG_ID, LONG_LENGTH, counters[i], SECPDU_PARSE_OK, LONG_INDEX);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(only_exact_length_is_accepted);
    RUN_TEST(unknown_and_own_ids_are_ignored);
    RUN_TEST(counter_is_big_endian);
    return UNITY_END();
}

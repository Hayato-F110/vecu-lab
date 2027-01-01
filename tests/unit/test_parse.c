/* 受信フレームの外側の解析（SWR-011・SWR-012 の入口）。
 * 同じ試験を、C（SecPdu_Parse）と Rust（Rust_Parse）に流す。どちらを試すかは、ビルドのときに PARSE_UNDER_TEST
 * で決める
 */
#include <string.h>

#include "SecPdu_Parse.h"
#include "unity.h"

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
#define TABLE_LENGTH (3U)
#define IGNORED_IDS (8U) /* 見本の数 */
#define COUNTERS (4U)
#define AREA_LENGTH (255U)
#define RESULT_SIZE (16U)
#define BITS_PER_BYTE (8U)
#define DIRTY_FILL (0xAA)
#define NO_COUNTER (0U)
#define LENGTHS (256U) /* 1バイトで表せる長さの数 */

/* 見本の1つ */
typedef struct
{
    uint64_t counter;
    uint32_t canId;
    uint32_t length;
} FrameSample;

void PARSE_UNDER_TEST(SecPdu_ParseTable table, SecPdu_Frame frame, SecPdu_ParseResult *result);
static void constants_agree(void);
static SecPdu_ParseResult Parse(FrameSample sample);
static void Check(FrameSample sample, uint8_t status, uint8_t index);
static void CheckLength(uint32_t canId, uint32_t length, uint32_t right);
static void only_exact_length_is_accepted(void);
static void unknown_and_own_ids_are_ignored(void);
static void counter_is_big_endian(void);

static const SecPdu_ParseEntry KnownFrames[TABLE_LENGTH] = {
    {.canId = SHORT_ID, .payloadLength = 8U, .isTx = FALSE},
    {.canId = OWN_ID, .payloadLength = 8U, .isTx = TRUE},
    {.canId = LONG_ID, .payloadLength = 24U, .isTx = FALSE}};
static uint8_t Area[AREA_LENGTH];
static const SecPdu_ParseResult NoResult = {.counter = 0U};

/* フレームを、置き場の後ろの端に詰めて渡す。長さの外を読めば、メモリーの検査（ASan）が止める */
static SecPdu_ParseResult Parse(FrameSample sample)
{
    static SecPdu_ParseResult result;
    SecPdu_ParseTable table;
    SecPdu_Frame given;
    uint8_t *exact;
    uint32_t i;
    SecPdu_ParseResult answer;

    explicit_bzero(Area, AREA_LENGTH);
    exact = &Area[AREA_LENGTH - sample.length];
    for (i = 0U; i < COUNTER_LENGTH; i++)
    {
        if (i < sample.length)
        {
            /* 上の桁から並べる（docs/standard/02-requirements.md） */
            exact[i] = (uint8_t)(sample.counter >> (BITS_PER_BYTE * (COUNTER_LENGTH - 1U - i)));
        }
        else
        {
            /* 短いフレーム。カウンターは途中までしかない */
        }
    }
    table.entries = KnownFrames;
    table.length = TABLE_LENGTH;
    given.data = exact;
    given.canId = sample.canId;
    given.length = (uint8_t)sample.length;
    (void)memset(&result, DIRTY_FILL, RESULT_SIZE); /* 書き忘れた欄が、0 に見えないように */
    PARSE_UNDER_TEST(table, given, &result);
    answer = result;
    result = NoResult;
    return answer;
}

static void Check(FrameSample sample, uint8_t status, uint8_t index)
{
    SecPdu_ParseResult result;

    result = Parse(sample);
    TEST_ASSERT_EQUAL_UINT8(status, result.status);
    TEST_ASSERT_EQUAL_UINT8(index, result.messageIndex);
    if (status == SECPDU_PARSE_OK)
    {
        TEST_ASSERT_EQUAL_UINT64(sample.counter, result.counter);
    }
    else
    {
        TEST_ASSERT_EQUAL_UINT64(0U, result.counter);
    }
}

/* right が、そのメッセージの正しい長さ */
static void CheckLength(uint32_t canId, uint32_t length, uint32_t right)
{
    FrameSample sample;
    uint8_t index;

    index = SHORT_INDEX;
    if (canId == LONG_ID)
    {
        index = LONG_INDEX;
    }
    else
    {
        /* 短いほうのメッセージ */
    }
    sample.counter = ANY_COUNTER;
    sample.canId = canId;
    sample.length = length;
    if (length == right)
    {
        Check(sample, SECPDU_PARSE_OK, index);
    }
    else
    {
        Check(sample, SECPDU_PARSE_BAD_LENGTH, index);
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

static void only_exact_length_is_accepted(void)
{
    uint32_t length;

    for (length = 0U; length < LENGTHS; length++)
    {
        CheckLength(SHORT_ID, length, SHORT_LENGTH);
        CheckLength(LONG_ID, length, LONG_LENGTH);
    }
}

static void unknown_and_own_ids_are_ignored(void)
{
    uint32_t i;
    FrameSample sample;
    static const uint32_t ids[IGNORED_IDS] = {0U,
                                              SHORT_ID - 1U,
                                              OWN_ID, /* 自分が送る側 */
                                              LONG_ID + 1U,
                                              SHORT_ID | EXTENDED,
                                              SHORT_ID | REMOTE,
                                              SHORT_ID | ERROR_FRAME,
                                              UINT32_MAX};

    sample.counter = ANY_COUNTER;
    sample.length = SHORT_LENGTH;
    for (i = 0U; i < IGNORED_IDS; i++)
    {
        sample.canId = ids[i];
        Check(sample, SECPDU_PARSE_IGNORED, NO_COUNTER);
    }
}

static void counter_is_big_endian(void)
{
    uint32_t i;
    FrameSample sample;
    static const uint64_t counters[COUNTERS] = {0U, 1U, 0x0102030405060708U, UINT64_MAX};

    for (i = 0U; i < COUNTERS; i++)
    {
        sample.counter = counters[i];
        sample.canId = SHORT_ID;
        sample.length = SHORT_LENGTH;
        Check(sample, SECPDU_PARSE_OK, SHORT_INDEX);
        sample.canId = LONG_ID;
        sample.length = LONG_LENGTH;
        Check(sample, SECPDU_PARSE_OK, LONG_INDEX);
    }
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(sizeof(SecPdu_ParseResult));
    TEST_ASSERT_EQUAL_UINT64(expected, RESULT_SIZE);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(only_exact_length_is_accepted);
    RUN_TEST(unknown_and_own_ids_are_ignored);
    RUN_TEST(counter_is_big_endian);
    failed = UNITY_END();
    return failed;
}

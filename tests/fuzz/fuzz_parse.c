/* C と Rust の解析に、同じでたらめな入力を入れ、結果が1つでも違えば止まる。流し方は tools/fuzz.sh
 */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "SecPdu_Parse.h"

/* それぞれの結果が、最後までに、これより少なければ、奥まで試せていない */
#define ENOUGH (1000U)

void Rust_Parse(const SecPdu_ParseTable *table, const SecPdu_Frame *frame, SecPdu_ParseResult *result);
int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

typedef enum
{
    SEEN_IGNORED,
    SEEN_BAD_LENGTH,
    SEEN_SHORT,
    SEEN_LONG,
    SEEN_COUNT
} SeenKind;

static const char *const SeenNames[SEEN_COUNT] = {"対象外", "長さの誤り", "正しい（全長32）",
                                                  "正しい（全長48）"};
static uint64_t Seen[SEEN_COUNT];

static const SecPdu_ParseEntry Table[] = {{.canId = 0x100U, .payloadLength = 8U, .isTx = false},
                                          {.canId = 0x101U, .payloadLength = 8U, .isTx = true},
                                          {.canId = 0x102U, .payloadLength = 24U, .isTx = false}};

static void Report(void)
{
    for (int i = 0; i < SEEN_COUNT; i++)
    {
        (void)printf("%s parse %s %" PRIu64 "\n", (Seen[i] < ENOUGH) ? "MISSING" : "SEEN", SeenNames[i],
                     Seen[i]);
    }
    (void)printf("SUMMARY parse 対象外=%" PRIu64 " 長さの誤り=%" PRIu64 " 正しい=%" PRIu64 "\n",
                 Seen[SEEN_IGNORED], Seen[SEEN_BAD_LENGTH], Seen[SEEN_SHORT] + Seen[SEEN_LONG]);
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    (void)argc;
    (void)argv;
    return atexit(Report);
}

/* 入力の1バイト目で ID を、2バイト目で長さを選び、残りを中身にする */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const uint32_t ids[] = {0x100U, 0x102U, 0x100U, 0x102U, 0x101U, 0x103U, 0x80000100U, 0U};
    static const uint8_t lengths[] = {32U, 48U, 32U, 48U, 31U, 33U, 0U, 64U};

    if (size >= 2U)
    {
        const uint32_t canId = ids[data[0] % (sizeof(ids) / sizeof(ids[0]))];
        const uint8_t length =
            ((data[1] & 0x80U) != 0U) ? (data[1] & 0x7FU) : lengths[data[1] % sizeof(lengths)];
        const size_t given = size - 2U;
        uint8_t *const frame = calloc((length > 0U) ? length : 1U, 1U); /* 長さちょうど */
        const SecPdu_ParseTable table = {.entries = Table, .length = 3U};
        const SecPdu_Frame received = {.data = frame, .canId = canId, .length = length};
        SecPdu_ParseResult c = {0};
        SecPdu_ParseResult rust = {0};

        if (frame == NULL)
        {
            abort();
        }
        (void)memcpy(frame, &data[2], (given < length) ? given : length);
        SecPdu_Parse(&table, &received, &c);
        Rust_Parse(&table, &received, &rust);
        free(frame);
        if ((c.status != rust.status) || (c.messageIndex != rust.messageIndex) || (c.counter != rust.counter))
        {
            (void)printf(
                "VIOLATION C-RUST ID=%" PRIx32 " 長さ=%u C=%u/%u/%" PRIu64 " Rust=%u/%u/%" PRIu64 "\n", canId,
                length, c.status, c.messageIndex, c.counter, rust.status, rust.messageIndex, rust.counter);
            (void)fflush(stdout); /* 書けなくても、次の行で止まる */
            abort();
        }
        Seen[(c.status == SECPDU_PARSE_OK) ? ((length == 32U) ? SEEN_SHORT : SEEN_LONG)
                                           : (SeenKind)c.status]++;
    }
    return 0;
}

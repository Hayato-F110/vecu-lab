/* C と Rust の解析に、同じでたらめな入力を入れ、結果が1つでも違えば止まる。流し方は tools/fuzz.sh */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rust_parse.h"

/* それぞれの結果が、最後までに、これより少なければ、奥まで試せていない */
#define ENOUGH (1000U)
#define HEAD_LENGTH (2U)  /* 入力の、ID と長さを選ぶ所 */
#define MAX_LENGTH (127U) /* 下の7ビットで選べる、いちばん長い長さ */
#define CHOICE_MASK (7U)  /* 表は、どちらも8つ */
#define CHOICES (8U)
#define DIRECT_FROM (0x80U) /* ここからは、下の7ビットをそのまま長さにする */
#define SHORT_LENGTH (32U)
#define ENTRIES (3U)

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

static const SecPdu_ParseEntry Table[ENTRIES] = {{.canId = 0x100U, .payloadLength = 8U, .isTx = false},
                                                 {.canId = 0x101U, .payloadLength = 8U, .isTx = true},
                                                 {.canId = 0x102U, .payloadLength = 24U, .isTx = false}};

static void Report(void);
static uint8_t ChooseLength(uint8_t choice);
static void Count(uint8_t status, uint8_t length);
static void Stop(SecPdu_Frame frame, SecPdu_ParseResult c, SecPdu_ParseResult rust);
static void Compare(SecPdu_Frame frame);

static void Report(void)
{
    uint32_t i;
    uint64_t right;
    const char *state;

    for (i = 0U; i < SEEN_COUNT; i++)
    {
        state = "SEEN";
        if (Seen[i] < ENOUGH)
        {
            state = "MISSING";
        }
        else
        {
            /* 十分に試せた */
        }
        (void)printf("%s parse %s %" PRIu64 "\n", state, SeenNames[i], Seen[i]); /* fuzz.sh が行を確かめる */
    }
    right = Seen[SEEN_SHORT] + Seen[SEEN_LONG];
    /* 同じく */
    (void)printf("SUMMARY parse 対象外=%" PRIu64 " 長さの誤り=%" PRIu64 " 正しい=%" PRIu64 "\n",
                 Seen[SEEN_IGNORED], Seen[SEEN_BAD_LENGTH], right);
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    int result;

    (void)argc;
    (void)argv;
    result = atexit(Report);
    return result;
}

static uint8_t ChooseLength(uint8_t choice)
{
    static const uint8_t lengths[CHOICES] = {32U, 48U, 32U, 48U, 31U, 33U, 0U, 64U};
    uint8_t length;

    if (choice >= DIRECT_FROM)
    {
        length = choice & MAX_LENGTH;
    }
    else
    {
        length = lengths[choice & CHOICE_MASK];
    }
    return length;
}

static void Count(uint8_t status, uint8_t length)
{
    uint32_t kind;

    kind = status; /* 対象外と、長さの誤りは、番号が同じ */
    if (status != SECPDU_PARSE_OK)
    {
        /* そのまま */
    }
    else if (length == SHORT_LENGTH)
    {
        kind = SEEN_SHORT;
    }
    else
    {
        kind = SEEN_LONG;
    }
    Seen[kind] = Seen[kind] + 1U; /* 64 ビットなので、一周しない */
}

/* 違いを表示して止まる */
static void Stop(SecPdu_Frame frame, SecPdu_ParseResult c, SecPdu_ParseResult rust)
{
    (void)printf("VIOLATION C-RUST ID=%" PRIx32 " 長さ=%u C=%u/%u/%" PRIu64 " Rust=%u/%u/%" PRIu64 "\n",
                 frame.canId, frame.length, c.status, c.messageIndex, c.counter, rust.status,
                 rust.messageIndex, rust.counter); /* 書けなくても、abort で止まる */
    (void)fflush(stdout);                          /* 同じく */
    abort();
}

static void Compare(SecPdu_Frame frame)
{
    static SecPdu_ParseResult c;
    static SecPdu_ParseResult rust;
    SecPdu_ParseTable table;
    bool same;

    table.entries = Table;
    table.length = ENTRIES;
    SecPdu_Parse(table, frame, &c);
    Rust_Parse(table, frame, &rust);
    same = RustParse_IsSame(c, rust);
    if (same == true)
    {
        Count(c.status, frame.length);
    }
    else
    {
        Stop(frame, c, rust);
    }
}

/* 入力の1バイト目で ID を、2バイト目で長さを選び、残りを中身にする */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const uint32_t ids[CHOICES] = {0x100U, 0x102U, 0x100U, 0x102U, 0x101U, 0x103U, 0x80000100U, 0U};
    static uint8_t space[MAX_LENGTH];
    SecPdu_Frame frame;
    size_t given;
    uint32_t start;
    int result;
    bool usable;

    usable = (data != NULL) && (size >= HEAD_LENGTH);
    if (usable == true)
    {
        frame.canId = ids[data[0] & CHOICE_MASK];
        frame.length = ChooseLength(data[1]);
        /* 置き場の終わりにそろえる。長さの先を読めば、置き場の外なので ASan が止める */
        start = MAX_LENGTH - frame.length;
        frame.data = &space[start];
        given = size - HEAD_LENGTH;
        if (given > frame.length)
        {
            given = frame.length;
        }
        else
        {
            /* 足りない分は 0 */
        }
        (void)memset(space, 0, MAX_LENGTH);
        (void)memcpy(&space[start], &data[HEAD_LENGTH], given);
        Compare(frame);
    }
    else
    {
        /* 選ぶ所がない入力 */
    }
    result = 0; /* 0 のほかは、libFuzzer が使い道を決めている */
    return result;
}

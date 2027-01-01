/* 入力の行の処理（EcuM_Input.c）に、でたらめな行を入れ、起きた出来事が fuzz_expect.c
 * の決めた並びと違えば止まる。 流し方は tools/fuzz.sh。 代役：読み込み（CMakeLists.txt が read
 * を替える）、1周期の処理、時計、値を受け取る RTE、記録 */
#include "fuzz_line.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "Dem.h"
#include "EcuM_Input.h"
#include "EcuM_Output.h"
#include "Os.h"
#include "Rte_Cbk.h"

/* それぞれの場面が、最後までに、これより少なければ、奥まで試せていない */
#define ENOUGH (100U)
#define MAX_INPUT (256U) /* tools/fuzz.sh の -max_len と同じ */
#define WORD_MAX (16U)   /* 言葉の長さの上限 */
#define TEXT_MAX ((MAX_INPUT * WORD_MAX) + 1U)
#define WORD_FROM (0xE0U) /* ここから32個は、下の4ビットの番号の、よく使う言葉に替える */
#define WORD_COUNT (16U)
#define WORD_BITS (0x0FU)
#define ZERO_WORD (15U) /* 値 0 の文字 */
#define MANUAL_BIT (1U)
#define LONG_LINE (128U)
#define IO_COUNT (2U)

int LLVMFuzzerInitialize(int *argc, char ***argv);
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
ssize_t __wrap_read(int fd, void *buffer, size_t size);

typedef enum
{
    SEEN_ACCEPTED,
    SEEN_BAD_VALUE,
    SEEN_TICKS,
    SEEN_REFUSED,
    SEEN_QUIT,
    SEEN_ZERO,
    SEEN_LONG,
    SEEN_COUNT
} SeenKind;

static const char *const SeenNames[SEEN_COUNT] = {"ACCEPTED", "BAD_VALUE",   "TICKS",    "REFUSED",
                                                  "QUIT",     "ZERO_LETTER", "LONG_LINE"};
static uint64_t Seen[SEEN_COUNT];

const char *const Bsw_IoNames[IO_COUNT] = {"door", "lock_request"};
const Bsw_EcuConfig Bsw_Ecu = {.name = "line", .ioCount = IO_COUNT};

static uint8_t Input[TEXT_MAX];
static size_t InputLength;
static size_t ReadTo;
static size_t ChunkLength;
static uint32_t Ticks;
static FuzzLine_Log Actual;
static FuzzLine_Log Expected;

static void Report(void);
static void Stop(const char *reason);
static void AddLetters(const char *letters, size_t length);
static void AddLetter(uint8_t letter);
static void AddByte(uint8_t byte);
static void See(SeenKind kind);
static void SeeEvent(uint32_t event);
static void SeeEvents(uint32_t from);
static void SeeLine(const uint8_t *line, size_t length);
static void ExpectAll(void);
static void RunAll(bool manual);
static void Compare(void);

static void Report(void)
{
    uint32_t i;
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
        (void)printf("%s %s %" PRIu64 "\n", state, SeenNames[i], Seen[i]); /* fuzz.sh が行を確かめる */
    }
    /* 同じく */
    (void)printf("SUMMARY line 値=%" PRIu64 " 時計=%" PRIu64 " 断った=%" PRIu64 " 終わり=%" PRIu64 "\n",
                 Seen[SEEN_ACCEPTED], Seen[SEEN_TICKS], Seen[SEEN_REFUSED], Seen[SEEN_QUIT]);
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
    int result;

    (void)argc;
    (void)argv;
    result = atexit(&Report);
    return result;
}

static void Stop(const char *reason)
{
    if (reason != NULL)
    {
        (void)printf("VIOLATION LINE %s\n", reason); /* 書けなくても、abort で止まる */
    }
    else
    {
        /* 理由がなくても、止める */
    }
    (void)fflush(stdout); /* 同じく */
    abort();
}

ssize_t __wrap_read(int fd, void *buffer, size_t size)
{
    size_t given;

    (void)fd;
    if (buffer == NULL)
    {
        Stop("読み込みの行き先がない");
    }
    else
    {
        /* 書く所がある */
    }
    given = InputLength - ReadTo;
    if (given > ChunkLength)
    {
        given = ChunkLength;
    }
    else
    {
        /* 残りの全部 */
    }
    if (given > size)
    {
        given = size;
    }
    else
    {
        /* 渡された所に入る */
    }
    (void)memcpy(buffer, &Input[ReadTo], given);
    ReadTo = ReadTo + given; /* 残りの長さより多くは渡さない */
    return (ssize_t)given;
}

void EcuM_RunOneTick(void)
{
    if (Ticks >= LINE_MAX_TICKS)
    {
        Stop("1行で、上限を超えて周期を進めた");
    }
    else
    {
        Ticks = Ticks + 1U;
    }
}

uint32_t Os_GetTick(void)
{
    return Ticks;
}

/* 時計の行の終わり */
void EcuMOutput_Done(uint32_t tick)
{
    uint32_t event;

    event = LINE_TICKS + tick;
    FuzzLine_Add(&Actual, event);
    Ticks = 0U;
}

Std_ReturnType Rte_OnIo(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result;
    uint32_t event;
    bool accepted;

    event = (LINE_SET * ((uint32_t)ioIndex + 1U)) + value;
    FuzzLine_Add(&Actual, event);
    accepted = FuzzLine_IsAccepted(value);
    result = E_NOT_OK;
    if (accepted == true)
    {
        result = E_OK;
    }
    else
    {
        /* 範囲の外 */
    }
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    (void)event;
    (void)source;
    FuzzLine_Add(&Actual, LINE_REFUSED);
}

static void AddLetters(const char *letters, size_t length)
{
    bool usable;

    usable = (letters != NULL) && (length <= (TEXT_MAX - InputLength));
    if (usable == true)
    {
        (void)memcpy(&Input[InputLength], letters, length);
        InputLength = InputLength + length; /* 上で、上限を確かめた */
    }
    else
    {
        Stop("入力の置き場所が足りない");
    }
}

static void AddLetter(uint8_t letter)
{
    if (InputLength < TEXT_MAX)
    {
        Input[InputLength] = letter;
        InputLength += 1U;
    }
    else
    {
        Stop("入力の置き場所が足りない");
    }
}

/* 入力の1バイトを、文字か、よく使う言葉に替える。でたらめな文字だけでは、命令の形にめったにならないため */
static void AddByte(uint8_t byte)
{
    static const char *const words[WORD_COUNT] = {
        "set ", "door", "lock_request", " ",     "tick ", "quit", "\n",         "0",
        "1",    "254",  "255",          "10000", "10001", " 1\n", "set door 1", ""};
    uint32_t word;
    size_t length;

    if (byte < WORD_FROM)
    {
        AddLetter(byte);
    }
    else
    {
        word = (uint32_t)byte & WORD_BITS;
        length = strlen(words[word]);
        AddLetters(words[word], length);
        if (word == ZERO_WORD)
        {
            AddLetter(0U);
        }
        else
        {
            /* 言葉を足した */
        }
    }
}

static void See(SeenKind kind)
{
    Seen[kind] = Seen[kind] + 1U; /* 64 ビットなので、一周しない */
}

static void SeeEvent(uint32_t event)
{
    uint32_t value;
    bool accepted;

    value = event & LINE_VALUE;
    accepted = FuzzLine_IsAccepted(value);
    if (event == LINE_STOPPED)
    {
        See(SEEN_QUIT);
    }
    else if (event == LINE_REFUSED)
    {
        See(SEEN_REFUSED);
    }
    else if (event >= LINE_TICKS)
    {
        See(SEEN_TICKS);
    }
    else if (accepted == true)
    {
        See(SEEN_ACCEPTED);
    }
    else
    {
        See(SEEN_BAD_VALUE);
    }
}

/* from 番目から後ろの、起きてほしい出来事を数える */
static void SeeEvents(uint32_t from)
{
    uint32_t i;

    for (i = from; i < Expected.count; i++)
    {
        SeeEvent(Expected.events[i]);
    }
}

static void SeeLine(const uint8_t *line, size_t length)
{
    const uint8_t *zero;

    if (line == NULL)
    {
        Stop("行がない");
    }
    else
    {
        /* 行がある */
    }
    zero = memchr(line, 0, length);
    if (zero != NULL)
    {
        See(SEEN_ZERO);
    }
    else
    {
        /* 値 0 の文字がない */
    }
    if (length >= LONG_LINE)
    {
        See(SEEN_LONG);
    }
    else
    {
        /* ふつうの長さ */
    }
}

/* 行に分けて、終わりの合図までの、起きてほしいことを並べる */
static void ExpectAll(void)
{
    size_t i;
    size_t start;
    uint32_t counted;
    uint32_t last;

    start = 0U;
    counted = 0U;
    last = 0U;
    for (i = 0U; i < InputLength; i++)
    {
        bool ends;

        ends = (Input[i] == (uint8_t)'\n') && (last != LINE_STOPPED);
        if (ends == true)
        {
            size_t length;

            length = i - start;
            SeeLine(&Input[start], length);
            FuzzLine_Expect(&Input[start], length, &Expected);
            last = Expected.events[Expected.count - 1U];
            SeeEvents(counted);
            counted = Expected.count;
            start = i + 1U;
        }
        else
        {
            /* 行の途中か、終わりの合図のあと */
        }
    }
}

/* 全部を読み終えるか、終わりの合図まで動かす */
static void RunAll(bool manual)
{
    size_t i;
    bool running;

    running = true;
    for (i = 0U; i < InputLength; i++)
    {
        bool reads;

        reads = running && (ReadTo < InputLength);
        if (reads == true)
        {
            running = EcuMInput_Read(manual);
        }
        else
        {
            /* 終わった */
        }
    }
    if (running == false)
    {
        FuzzLine_Add(&Actual, LINE_STOPPED);
    }
    else
    {
        /* 最後まで読んだ */
    }
}

static void Compare(void)
{
    uint32_t i;

    if (Actual.count != Expected.count)
    {
        Stop("起きた出来事の数が違う");
    }
    else
    {
        /* 中身を比べる */
    }
    for (i = 0U; i < Expected.count; i++)
    {
        if (Actual.events[i] != Expected.events[i])
        {
            Stop("起きた出来事が違う");
        }
        else
        {
            /* 同じ */
        }
    }
}

/* 入力の1バイト目で、時計の行を受けるかと、1回に読める長さを選び、残りを行にする。
 * 最後に改行を足す。行の残りが次の入力に混ざると、同じ入力で再現しないため */
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    size_t i;
    bool usable;
    bool manual;
    int result;

    usable = (data != NULL) && (size > 0U) && (size <= MAX_INPUT);
    if (usable == true)
    {
        InputLength = 0U;
        ReadTo = 0U;
        Ticks = 0U;
        Actual.count = 0U;
        Expected.count = 0U;
        manual = ((data[0] & MANUAL_BIT) != 0U);
        ChunkLength = ((size_t)data[0] >> 1U) + 1U;
        for (i = 1U; i < size; i++)
        {
            AddByte(data[i]);
        }
        AddLetters("\n", 1U);
        FuzzLine_TakeTicks(manual);
        ExpectAll();
        RunAll(manual);
        Compare();
    }
    else
    {
        /* 選ぶ所がない入力 */
    }
    result = 0; /* 0 のほかは、libFuzzer が使い道を決めている */
    return result;
}

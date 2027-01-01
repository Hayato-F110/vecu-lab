/* 入力の行1つで、起きてほしい出来事を決める。ECU（EcuM_Input.c）が使う sscanf・strtoul
 * を使わず、1文字ずつ読む。 行の決まり：set <io の名前> <値> / tick <回数> / quit。set
 * の後ろの空白は、なくても受ける（今の ECU と同じ） */
#include <stdlib.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "fuzz_line.h"

#define TEXT_LENGTH (127U) /* これより長い行は、最後の文字を ? に替えて、値として読めなくする */
#define MAX_DIGITS (32U)
#define NOT_NUMBER (UINT32_MAX)
#define HUGE_NUMBER (1000000U) /* ここから先は、どこでも断る大きさなので、計算しない */
#define TEN (10U)
#define NO_IO (UINT32_MAX)
#define SET_LENGTH (3U)
#define TICK_LENGTH (5U)
#define QUIT_LENGTH (4U)
#define ALL_SAME (0)

static uint8_t Text[TEXT_LENGTH + 1U];
static size_t TextEnd; /* Text に写した文字の数 */
static bool TakesTicks;

static uint8_t ReadableLetter(uint8_t letter);
static void Keep(const uint8_t *line, size_t length);
static bool IsBlank(uint8_t letter);
static size_t FindFrom(size_t from, bool blank);
static bool StartsWith(const char *word, size_t length);
static uint32_t ReadNumber(size_t from, size_t to);
static uint32_t FindIo(size_t from, size_t to);
static uint32_t ReadValue(size_t from);
static void ExpectSet(size_t from, FuzzLine_Log *log);
static uint32_t ExpectCommand(void);

void FuzzLine_Add(FuzzLine_Log *log, uint32_t event)
{
    bool usable;

    usable = (log != NULL) && (log->count < LINE_MAX_EVENTS);
    if (usable == true)
    {
        log->events[log->count] = event;
        log->count = log->count + 1U; /* 上で、上限を確かめた */
    }
    else
    {
        abort(); /* 入力の長さから、あふれないはず */
    }
}

void FuzzLine_TakeTicks(bool takes)
{
    TakesTicks = takes;
}

bool FuzzLine_IsAccepted(uint32_t value)
{
    bool accepted;

    accepted = (value <= 1U);
    return accepted;
}

/* 値 0 の文字は ? に替える */
static uint8_t ReadableLetter(uint8_t letter)
{
    uint8_t readable;

    readable = letter;
    if (letter == 0U)
    {
        readable = (uint8_t)'?';
    }
    else
    {
        /* ふつうの文字 */
    }
    return readable;
}

/* 値 0 の文字と、長すぎる行の終わりを ? に替えて、写す */
static void Keep(const uint8_t *line, size_t length)
{
    size_t i;

    if (line == NULL)
    {
        abort();
    }
    else
    {
        /* 行がある */
    }
    TextEnd = length;
    if (length > TEXT_LENGTH)
    {
        TextEnd = TEXT_LENGTH;
    }
    else
    {
        /* 全部が入る */
    }
    for (i = 0U; i < TextEnd; i++)
    {
        Text[i] = ReadableLetter(line[i]);
    }
    if (length > TEXT_LENGTH)
    {
        Text[TEXT_LENGTH - 1U] = (uint8_t)'?';
    }
    else
    {
        /* 長くない */
    }
}

static bool IsBlank(uint8_t letter)
{
    bool blank;

    blank = (letter == (uint8_t)' ') || ((letter >= (uint8_t)'\t') && (letter <= (uint8_t)'\r'));
    return blank;
}

/* from から、空白（blank が false なら、空白でない文字）を探す。なければ、行の終わり */
static size_t FindFrom(size_t from, bool blank)
{
    size_t i;
    size_t found;

    found = TextEnd;
    for (i = from; i < TextEnd; i++)
    {
        bool same;

        same = IsBlank(Text[i]);
        same = (same == blank) && (found == TextEnd);
        if (same == true)
        {
            found = i;
        }
        else
        {
            /* 探している文字でないか、もう見つけた */
        }
    }
    return found;
}

static bool StartsWith(const char *word, size_t length)
{
    int difference;
    bool starts;

    if (word == NULL)
    {
        abort();
    }
    else
    {
        /* 言葉がある */
    }
    difference = memcmp(Text, word, length);
    starts = (difference == ALL_SAME) && (TextEnd >= length);
    return starts;
}

/* from から to の前までが、10進の数だけなら、その値。符号や、ほかの文字があれば NOT_NUMBER */
static uint32_t ReadNumber(size_t from, size_t to)
{
    size_t i;
    uint32_t number;

    number = 0U;
    if (from >= to)
    {
        number = NOT_NUMBER;
    }
    else
    {
        /* 1文字はある */
    }
    for (i = from; i < to; i++)
    {
        bool digit;

        digit = (Text[i] >= (uint8_t)'0') && (Text[i] <= (uint8_t)'9') && (number != NOT_NUMBER);
        if (digit == false)
        {
            number = NOT_NUMBER;
        }
        else if (number < HUGE_NUMBER)
        {
            number = (number * TEN) + ((uint32_t)Text[i] - (uint32_t)'0');
        }
        else
        {
            /* もう十分に大きい */
        }
    }
    return number;
}

static uint32_t FindIo(size_t from, size_t to)
{
    uint8_t i;
    uint32_t found;

    found = NO_IO;
    for (i = 0U; i < Bsw_Ecu.ioCount; i++)
    {
        size_t length;
        size_t end;
        int difference;
        bool same;

        length = strlen(Bsw_IoNames[i]);
        end = from + length;
        difference = 1;
        if (end == to)
        {
            difference = memcmp(&Text[from], Bsw_IoNames[i], length);
        }
        else
        {
            /* 長さが違う。比べると、行の終わりより先を読む */
        }
        same = (difference == ALL_SAME);
        if (same == true)
        {
            found = i;
        }
        else
        {
            /* 別の名前 */
        }
    }
    return found;
}

/* 名前の後ろの値。1つの数だけでなければ、どの型にもない値 */
static uint32_t ReadValue(size_t from)
{
    size_t start;
    size_t end;
    size_t rest;
    uint32_t value;
    bool usable;

    start = FindFrom(from, false);
    end = FindFrom(start, true);
    rest = FindFrom(end, false);
    value = ReadNumber(start, end);
    usable = (rest == TextEnd) && ((end - start) <= MAX_DIGITS) && (value < LINE_BAD_VALUE);
    if (usable == false)
    {
        value = LINE_BAD_VALUE;
    }
    else
    {
        /* 読めた */
    }
    return value;
}

/* set の行。名前は from から */
static void ExpectSet(size_t from, FuzzLine_Log *log)
{
    size_t end;
    uint32_t io;
    uint32_t value;
    bool accepted;

    if (log == NULL)
    {
        abort();
    }
    else
    {
        /* 書く所がある */
    }
    end = FindFrom(from, true);
    io = FindIo(from, end);
    accepted = false;
    if (io != NO_IO)
    {
        value = ReadValue(end);
        accepted = FuzzLine_IsAccepted(value);
        value = (LINE_SET * (io + 1U)) + value; /* 値は255以下なので、io の番号と混ざらない */
        FuzzLine_Add(log, value);
    }
    else
    {
        /* 知らない io */
    }
    if (accepted == false)
    {
        FuzzLine_Add(log, LINE_REFUSED);
    }
    else
    {
        /* 受け入れた */
    }
}

/* set でない行 */
static uint32_t ExpectCommand(void)
{
    bool ticks;
    bool quits;
    uint32_t count;
    uint32_t event;

    event = LINE_REFUSED;
    ticks = StartsWith("tick ", TICK_LENGTH);
    count = ReadNumber(TICK_LENGTH, TextEnd);
    ticks = ticks && TakesTicks && (count <= LINE_MAX_TICKS);
    quits = StartsWith("quit", QUIT_LENGTH);
    quits = quits && (TextEnd == QUIT_LENGTH);
    if (ticks == true)
    {
        event = LINE_TICKS + count;
    }
    else if (quits == true)
    {
        event = LINE_STOPPED;
    }
    else
    {
        /* 知らない行か、受けられない回数 */
    }
    return event;
}

void FuzzLine_Expect(const uint8_t *line, size_t length, FuzzLine_Log *log)
{
    bool usable;
    bool sets;
    size_t name;
    uint32_t event;

    usable = (line != NULL) && (log != NULL);
    if (usable == true)
    {
        Keep(line, length);
        sets = StartsWith("set", SET_LENGTH);
        name = FindFrom(SET_LENGTH, false);
        sets = sets && (name < TextEnd);
        if (sets == true)
        {
            ExpectSet(name, log);
        }
        else
        {
            event = ExpectCommand();
            FuzzLine_Add(log, event);
        }
    }
    else
    {
        abort(); /* 呼ぶ側の誤り */
    }
}

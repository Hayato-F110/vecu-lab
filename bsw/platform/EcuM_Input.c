/* 標準入力の行（PC の上の入力）を読み、io の値・時計・終わりの合図に分ける。
 * 入力の行：set <io の名前> <値>  /  tick <回数>（--manual のときだけ）  /  quit
 */
#include "EcuM_Input.h"

#include <ctype.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>
#include <string.h>

#include <unistd.h>

#include "Bsw_Cfg.h"
#include "Dem.h"
#include "EcuM_Output.h"
#include "Os.h"
#include "Rte_Cbk.h"

#define LINE_LENGTH (128U)
#define LINE_END (LINE_LENGTH - 1U) /* 文字列の終わりの印を置く所 */

#define DECIMAL (10)
/* io の名前は31文字まで。1文字多く読み、長い名前を切り詰めて別の io と取り違えない。
 * sscanf の %32s と同じ数。31文字は設定のスキーマの上限で、tests/gen/test_vecugen.py が突き合わせる */
#define WORD_LENGTH (32U)
#define SET_WITH_VALUE (2) /* 「set 名前 値」の、名前と値を読めた */
#define TICK_COMMAND ("tick ")
#define TICK_LENGTH (sizeof(TICK_COMMAND) - 1U)
#define MAX_TICKS (10000U) /* 1行で進める回数の上限。これより大きいと、次の行を長い間読めない */

static bool KeepRunning;
static bool ReadsTicks; /* tick の行を受ける（--manual のとき） */

static bool ParseNumber(const char *text, unsigned long *value);
static bool ParseTicks(const char *text, unsigned long *count);
static uint8_t ParseIoValue(const char *text);
static bool SetNamedIo(uint8_t ioIndex, const char *name, uint8_t value);
static void SetIo(const char *name, uint8_t value);
static void RunTicks(unsigned long count);
static void HandleCommand(const char *line);
static void HandleLine(const char *line);
static char ReplaceZero(char letter);
static void AddLetter(char letter);

/* 10進の数だけでできた文字を読む。符号・余分な文字・型に入らない大きさは断る */
static bool ParseNumber(const char *text, unsigned long *value)
{
    static char *end;
    int digit;
    bool ok;

    ok = (text != NULL) && (value != NULL);
    if (ok == true)
    {
        errno = 0;
        *value = strtoul(text, &end, DECIMAL);
        ok = (*end == '\0') && (errno == 0);
        digit = isdigit((unsigned char)text[0]);
        ok = ok && (digit != 0);
    }
    else
    {
        /* 読むものがない */
    }
    return ok;
}

/* 時計を進める回数。上限を超える数は断る */
static bool ParseTicks(const char *text, unsigned long *count)
{
    bool ok;

    ok = (text != NULL) && (count != NULL);
    if (ok == true)
    {
        ok = ParseNumber(text, count);
        ok = ok && (*count <= MAX_TICKS);
    }
    else
    {
        /* 読むものがない */
    }
    return ok;
}

/* 0〜254 の数だけを読む。それ以外は、どの型にもない値（255）にして、RTE に断らせる */
static uint8_t ParseIoValue(const char *text)
{
    static unsigned long value;
    uint8_t result;
    bool ok;

    value = 0U;
    result = UINT8_MAX;
    ok = false;
    if (text != NULL)
    {
        ok = ParseNumber(text, &value);
        ok = ok && (value < UINT8_MAX);
    }
    else
    {
        /* 読むものがない */
    }
    if (ok == true)
    {
        result = (uint8_t)value;
    }
    else
    {
        /* 数でないか、大きすぎる */
    }
    return result;
}

/* 番号の io が name なら、値を RTE に渡して true */
static bool SetNamedIo(uint8_t ioIndex, const char *name, uint8_t value)
{
    int difference;
    bool same;
    Std_ReturnType result;

    same = false;
    if (name != NULL)
    {
        difference = strcmp(Bsw_IoNames[ioIndex], name);
        same = (difference == 0);
    }
    else
    {
        /* 名前がない */
    }
    result = E_OK;
    if (same == true)
    {
        result = Rte_OnIo(ioIndex, value);
    }
    else
    {
        /* 別の io */
    }
    if (result != E_OK)
    {
        Dem_Report("IO_INVALID", name);
    }
    else
    {
        /* RTE が受け取ったか、別の io */
    }
    return same;
}

static void SetIo(const char *name, uint8_t value)
{
    uint8_t i;
    bool found;

    found = false;
    if (name != NULL)
    {
        for (i = 0U; i < Bsw_Ecu.ioCount; i++)
        {
            bool same;

            same = SetNamedIo(i, name, value);
            found = found || same;
        }
    }
    else
    {
        /* 起きない。HandleLine は、いつも名前を渡す */
    }
    if (found == false)
    {
        Dem_Report("IO_UNKNOWN", "stdin");
    }
    else
    {
        /* 上で渡した */
    }
}

static void RunTicks(unsigned long count)
{
    unsigned long i;
    uint32_t tick;

    for (i = 0U; i < count; i++)
    {
        EcuM_RunOneTick();
    }
    tick = Os_GetTick();
    EcuMOutput_Done(tick);
}

/* set でない行 */
static void HandleCommand(const char *line)
{
    static unsigned long count;
    int notTick;
    int notQuit;
    bool isTick;

    isTick = false;
    notQuit = 1;
    if (line != NULL)
    {
        notQuit = strcmp(line, "quit");
        notTick = strncmp(line, TICK_COMMAND, TICK_LENGTH);
        isTick = ReadsTicks && (notTick == 0);
    }
    else
    {
        /* 起きない。HandleLine は、いつも行を渡す */
    }
    if (isTick == true)
    {
        isTick = ParseTicks(&line[TICK_LENGTH], &count);
    }
    else
    {
        /* 時計を進める行ではない */
    }
    if (isTick == true)
    {
        RunTicks(count);
    }
    else if (notQuit == 0)
    {
        KeepRunning = false;
    }
    else
    {
        Dem_Report("COMMAND_INVALID", "stdin");
    }
}

static void HandleLine(const char *line)
{
    static char name[WORD_LENGTH + 1U];
    static char text[WORD_LENGTH + 1U];
    static char extra;
    int fields;
    uint8_t value;

    fields = 0;
    if (line != NULL)
    {
        fields = sscanf(line, "set %32s %32s %c", name, text, &extra);
    }
    else
    {
        /* 起きない。AddLetter は、いつも行を渡す */
    }
    /* 値がない・後ろに余分があるときも、行ごと捨てない。捨てると、前の値を信じ続けてしまう */
    value = UINT8_MAX;
    if (fields == SET_WITH_VALUE)
    {
        value = ParseIoValue(text);
    }
    else
    {
        /* 値を読めない。どの型にもない値のまま渡し、RTE に断らせる */
    }
    if (fields >= 1)
    {
        SetIo(name, value);
    }
    else
    {
        HandleCommand(line);
    }
}

/* 値 0 の文字は文字列の終わりの印と同じなので、その後ろを読まずに受け入れてしまう。
 * 別の文字に替えて、値として読めないようにする */
static char ReplaceZero(char letter)
{
    char replaced;

    replaced = letter;
    if (letter == '\0')
    {
        replaced = '?';
    }
    else
    {
        /* ふつうの文字 */
    }
    return replaced;
}

/* 1文字を足す。行が終わったら動かす */
static void AddLetter(char letter)
{
    static char line[LINE_LENGTH];
    static size_t used;

    if (letter == '\n')
    {
        line[used] = '\0';
        used = 0U;
        HandleLine(line);
    }
    else if (used < LINE_END)
    {
        line[used] = ReplaceZero(letter);
        used++;
    }
    else
    {
        /* 長すぎる行は、余分な文字を残して、値として読めないようにする */
        line[used - 1U] = '?';
    }
}

bool EcuMInput_Read(bool manual)
{
    size_t i;
    size_t count;
    static char chunk[LINE_LENGTH];
    ssize_t size;

    ReadsTicks = manual;
    KeepRunning = true;
    count = 0U;
    size = read(STDIN_FILENO, chunk, LINE_LENGTH);
    if (size > 0)
    {
        count = (size_t)size; /* 届いた分を、下で行に分ける */
    }
    else
    {
        /* 0 は、入力が閉じた */
        KeepRunning = (size < 0) && (errno == EINTR); /* cppcheck-suppress misra-c2012-22.10 ; DEV-012 */
    }
    for (i = 0U; i < count; i++)
    {
        if (KeepRunning == true)
        {
            AddLetter(chunk[i]);
        }
        else
        {
            /* 終わりの合図のあとの行は、動かさない */
        }
    }
    return KeepRunning;
}

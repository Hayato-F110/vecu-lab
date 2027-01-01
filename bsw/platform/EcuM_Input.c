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
#include "Posix.h"
#include "Rte_Cbk.h"

#define LINE_LENGTH (128U)
#define LINE_END (127U) /* 文字列の終わりの印を置く所 */

#define DECIMAL (10)
/* io の名前は31文字まで。1文字多く読み、長い名前を切り詰めて別の io と取り違えない。
 * sscanf の %32s の数に、終わりの印を足した数。31文字は設定のスキーマの上限で、tests/gen/test_vecugen.py
 * が突き合わせる */
#define WORD_SIZE (33U)
#define EXTRA_SIZE (2U) /* 余分な文字の1つ目（%1s）と、終わりの印 */
#define SET_FORMAT ("set %32s %32s %1s")
#define SET_NAME_ONLY (1)  /* 「set 名前」の、名前だけを読めた */
#define SET_WITH_VALUE (2) /* 「set 名前 値」の、名前と値を読めた */
#define TICK_COMMAND ("tick ")
#define TICK_LENGTH (5U) /* TICK_COMMAND の長さ。終わりの印は入れない */
#define QUIT_COMMAND ("quit")
#define SAME_TEXT (0) /* strcmp の、同じときの値 */
#define NOT_DIGIT (0) /* isdigit の、数字でないときの値 */
#define NO_NUMBER_ERROR (0)
#define TEXT_END ('\0')
#define NEW_LINE ('\n')
#define WRONG_LETTER ('?') /* 値として読めない文字 */
#define INPUT_NAME ("stdin")
#define MAX_TICKS (10000U) /* 1行で進める回数の上限。これより大きいと、次の行を長い間読めない */

/* set の行を分けた言葉 */
typedef struct
{
    char name[WORD_SIZE];
    char value[WORD_SIZE];
    char extra[EXTRA_SIZE]; /* 後ろの余分な文字 */
} SetWords;

static uint8_t ParseNumber(const char *text, unsigned long *value);
static uint8_t ParseTicks(const char *text, unsigned long *count);
static uint8_t ParseIoValue(const char *text);
static uint8_t FindIo(const char *name);
static void SetIo(const char *name, uint8_t value);
static void RunTicks(unsigned long count);
static void HandleTick(const char *text);
static void HandleCommand(const char *text);
static void HandleLine(const char *text);
static char ReplaceZero(char letter);
static void AddLetter(char letter);

static uint8_t KeepRunning;
static uint8_t ReadsTicks; /* tick の行を受ける（--manual のとき） */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static char Line[LINE_LENGTH]; /* 読んでいる途中の行 */
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static size_t Used;
/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static char Chunk[LINE_LENGTH]; /* 1回に読んだ分 */

/* 10進の数だけでできた文字を読む。符号・余分な文字・型に入らない大きさは断る */
static uint8_t ParseNumber(const char *text, unsigned long *value)
{
    static char *end;
    char last;
    int digit;
    int error;
    uint8_t ok;

    ok = FALSE;
    if ((text != NULL) && (value != NULL))
    {
        errno = 0;
        *value = strtoul(text, &end, DECIMAL); /* cppcheck-suppress misra-c2012-22.9 ; DEV-014 */
        error = errno;
        last = *end;
        digit = isdigit((unsigned char)text[0]);
        if ((last == TEXT_END) && (error == NO_NUMBER_ERROR) && (digit != NOT_DIGIT))
        {
            ok = TRUE;
        }
        else
        {
            /* 数字だけではないか、大きすぎる */
        }
    }
    else
    {
        /* 読むものがない */
    }
    end = NULL;
    return ok;
}

/* 時計を進める回数。上限を超える数は断る */
static uint8_t ParseTicks(const char *text, unsigned long *count)
{
    uint8_t ok;

    ok = FALSE;
    if ((text != NULL) && (count != NULL))
    {
        ok = ParseNumber(text, count);
        if (*count > MAX_TICKS)
        {
            ok = FALSE;
        }
        else
        {
            /* 数として読めていれば、使える */
        }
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
    uint8_t ok;

    value = 0U;
    result = UINT8_MAX;
    ok = FALSE;
    if (text != NULL)
    {
        ok = ParseNumber(text, &value);
    }
    else
    {
        /* 読むものがない */
    }
    if ((ok == TRUE) && (value < UINT8_MAX))
    {
        result = (uint8_t)value;
    }
    else
    {
        /* 数でないか、大きすぎる */
    }
    value = 0U;
    return result;
}

/* name の io の番号を返す。なければ、io の数を返す */
static uint8_t FindIo(const char *name)
{
    int difference;
    uint8_t i;
    uint8_t found;

    found = Bsw_Ecu.ioCount;
    if (name != NULL)
    {
        for (i = 0U; i < Bsw_Ecu.ioCount; i++)
        {
            difference = strcmp(Bsw_IoNames[i], name);
            if (difference == SAME_TEXT)
            {
                found = i; /* 同じ名前の io は、1つしかない（設定の確かめ） */
            }
            else
            {
                /* 別の io */
            }
        }
    }
    else
    {
        /* 起きない。HandleLine は、いつも名前を渡す */
    }
    return found;
}

static void SetIo(const char *name, uint8_t value)
{
    uint8_t ioIndex;
    Std_ReturnType result;

    ioIndex = FindIo(name);
    if (ioIndex == Bsw_Ecu.ioCount)
    {
        Dem_Report(DEM_IO_UNKNOWN, INPUT_NAME);
    }
    else if (name != NULL)
    {
        result = Rte_OnIo(ioIndex, value);
        if (result != E_OK)
        {
            Dem_Report(DEM_IO_INVALID, name);
        }
        else
        {
            /* RTE が受け取った */
        }
    }
    else
    {
        /* 起きない。名前がなければ、FindIo が見つけない */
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

/* 「tick 」の後ろの回数だけ、時計を進める */
static void HandleTick(const char *text)
{
    static unsigned long count;
    uint8_t ok;

    ok = FALSE;
    if (text != NULL)
    {
        ok = ParseTicks(text, &count);
    }
    else
    {
        /* 起きない。HandleCommand は、いつも文字を渡す */
    }
    if (ok == TRUE)
    {
        RunTicks(count);
    }
    else
    {
        Dem_Report(DEM_COMMAND_INVALID, INPUT_NAME);
    }
    count = 0U;
}

/* set でない行 */
static void HandleCommand(const char *text)
{
    int notTick;
    int notQuit;

    notTick = 1;
    notQuit = 1;
    if (text != NULL)
    {
        notTick = strncmp(text, TICK_COMMAND, TICK_LENGTH);
        notQuit = strcmp(text, QUIT_COMMAND);
    }
    else
    {
        /* 起きない。HandleLine は、いつも行を渡す */
    }
    if ((ReadsTicks == TRUE) && (notTick == SAME_TEXT))
    {
        HandleTick(&text[TICK_LENGTH]);
    }
    else if (notQuit == SAME_TEXT)
    {
        KeepRunning = FALSE;
    }
    else
    {
        Dem_Report(DEM_COMMAND_INVALID, INPUT_NAME);
    }
}

static void HandleLine(const char *text)
{
    static const SetWords noWords = {.extra = {0}};
    static SetWords words;
    int fields;
    uint8_t value;

    fields = 0;
    if (text != NULL)
    {
        fields = sscanf(text, SET_FORMAT, words.name, words.value, words.extra);
    }
    else
    {
        /* 起きない。AddLetter は、いつも行を渡す */
    }
    /* 値がない・後ろに余分があるときも、行ごと捨てない。捨てると、前の値を信じ続けてしまう */
    value = UINT8_MAX;
    if (fields == SET_WITH_VALUE)
    {
        value = ParseIoValue(words.value);
    }
    else
    {
        /* 値を読めない。どの型にもない値のまま渡し、RTE に断らせる */
    }
    if (fields >= SET_NAME_ONLY)
    {
        SetIo(words.name, value);
    }
    else
    {
        HandleCommand(text);
    }
    words = noWords;
}

/* 値 0 の文字は文字列の終わりの印と同じなので、その後ろを読まずに受け入れてしまう。
 * 別の文字に替えて、値として読めないようにする */
static char ReplaceZero(char letter)
{
    char replaced;

    replaced = letter;
    if (letter == TEXT_END)
    {
        replaced = WRONG_LETTER;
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
    if (letter == NEW_LINE)
    {
        Line[Used] = TEXT_END;
        Used = 0U;
        HandleLine(Line);
    }
    else if (Used < LINE_END)
    {
        Line[Used] = ReplaceZero(letter);
        Used++;
    }
    else
    {
        /* 長すぎる行は、余分な文字を残して、値として読めないようにする */
        Line[Used - 1U] = WRONG_LETTER;
    }
}

uint8_t EcuMInput_Read(uint8_t manual)
{
    size_t i;
    size_t count;
    ssize_t size;
    int error;

    ReadsTicks = manual;
    KeepRunning = TRUE;
    count = 0U;
    size = read(STDIN_FILENO, Chunk, LINE_LENGTH);
    error = errno; /* 読めたときの値は決まっていないので、失敗のときだけ見る */
    if (size > NO_BYTES)
    {
        count = (size_t)size; /* 届いた分を、下で行に分ける */
    }
    else if ((size == NO_BYTES) || (error != EINTR))
    {
        KeepRunning = FALSE; /* 入力が閉じたか、読めない */
    }
    else
    {
        /* 合図で中断した。次にまた読む */
    }
    for (i = 0U; i < count; i++)
    {
        if (KeepRunning == TRUE)
        {
            AddLetter(Chunk[i]);
        }
        else
        {
            /* 終わりの合図のあとの行は、動かさない */
        }
    }
    return KeepRunning;
}

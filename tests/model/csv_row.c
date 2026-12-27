/* csv_row.h の中身 */
#include "csv_row.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#define MAX_ROWS (1000000U) /* 読む行の上限。試験の入力は、これよりずっと短い */
#define LINE_LENGTH (64)
#define FIELDS (3)         /* 1行の値の数 */
#define SPEED_LIMIT (250U) /* config/system.yaml の車速の範囲の上限 */

static bool IsAllowed(Csv_Row row);
static Csv_Result SkipHeader(void);
static Csv_Result Parse(const char *line, Csv_Row *row);
static Csv_Result Read(Csv_Row *row);
static Csv_Result ReadAndStep(Csv_Step step);

static bool IsAllowed(Csv_Row row)
{
    bool speedIsKnown;
    bool speedIsUnknown;
    bool allowed;

    speedIsKnown = (row.speed <= SPEED_LIMIT);
    speedIsUnknown = (row.speed == CSV_SPEED_UNKNOWN);
    allowed = speedIsKnown || speedIsUnknown;
    allowed = allowed && (row.request <= 1U) && (row.door <= CSV_DOOR_OPEN);
    return allowed;
}

/* 見出しの1行を読み飛ばす。なければ CSV_BAD */
static Csv_Result SkipHeader(void)
{
    static char line[LINE_LENGTH];
    Csv_Result result;
    const char *got;

    result = CSV_ROW;
    got = fgets(line, LINE_LENGTH, stdin);
    if (got == NULL)
    {
        result = CSV_BAD;
    }
    else
    {
        /* 中身は、比べる側が作ったもの */
    }
    return result;
}

/* 1行を読み取る。値の数か範囲が違えば CSV_BAD */
static Csv_Result Parse(const char *line, Csv_Row *row)
{
    static Csv_Row found;
    static char rest; /* 3つの値のあとに残った文字 */
    Csv_Result result;
    int fields;
    bool ready;
    bool allowed;

    result = CSV_BAD;
    ready = (line != NULL) && (row != NULL);
    if (ready == true)
    {
        fields = sscanf(line, "%u,%u,%u %c", &found.request, &found.door, &found.speed, &rest);
        allowed = IsAllowed(found);
        allowed = allowed && (fields == FIELDS);
        if (allowed == true)
        {
            *row = found;
            result = CSV_ROW;
        }
        else
        {
            /* 数の合わない行か、範囲の外の値 */
        }
    }
    else
    {
        /* 呼ぶ側の誤り */
    }
    return result;
}

static Csv_Result Read(Csv_Row *row)
{
    static char line[LINE_LENGTH];
    Csv_Result result;
    const char *got;

    got = fgets(line, LINE_LENGTH, stdin);
    if (row == NULL)
    {
        result = CSV_BAD;
    }
    else if (got == NULL)
    {
        result = CSV_END;
    }
    else
    {
        result = Parse(line, row);
    }
    return result;
}

/* 1行読めたら、1周期動かす */
static Csv_Result ReadAndStep(Csv_Step step)
{
    static Csv_Row row;
    Csv_Result result;

    result = Read(&row);
    if (step == NULL)
    {
        result = CSV_BAD;
    }
    else if (result == CSV_ROW)
    {
        step(row);
    }
    else
    {
        /* 終わったか、決まりと違う行があった */
    }
    return result;
}

Csv_Result Csv_Run(Csv_Step step)
{
    Csv_Result result;
    uint32_t i;

    result = CSV_BAD;
    if (step != NULL)
    {
        result = SkipHeader();
    }
    else
    {
        /* 呼ぶ側の誤り */
    }
    (void)puts("lock,fault,deny,motion,state"); /* 出なければ、比べる側で落ちる */
    for (i = 0U; i < MAX_ROWS; i++)
    {
        if (result == CSV_ROW)
        {
            result = ReadAndStep(step);
        }
        else
        {
            /* もう動かさない */
        }
    }
    return result;
}

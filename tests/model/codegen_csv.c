/* モデルから生成した C に、入力の CSV を1周期ずつ入れ、出力の CSV を書く（比較用。ECU には載せない）。
 * 入出力の形は smart_unlock_csv.c と同じ。値の意味は cases.py。モデルの値が CSV の値なので、置き換えはない */
#include "smart_unlock_model.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "csv_row.h"

static void Step(Csv_Row row);
static Csv_Result ReadAndStep(void);

/* 1周期動かし、出力を1行書く */
static void Step(Csv_Row row)
{
    smart_unlock_model_U.request = (uint8_T)row.request;
    smart_unlock_model_U.door = (uint8_T)row.door;
    smart_unlock_model_U.speed = (uint8_T)row.speed;
    smart_unlock_model_step();
    /* 出なければ、比べる側で落ちる */
    (void)printf("%u,%u,%u,%u,%u\n", smart_unlock_model_Y.lock, smart_unlock_model_Y.fault,
                 smart_unlock_model_Y.deny, smart_unlock_model_Y.motion, smart_unlock_model_Y.state);
}

/* 1行読めたら、1周期動かす */
static Csv_Result ReadAndStep(void)
{
    static Csv_Row row;
    Csv_Result result;

    result = Csv_Read(&row);
    if (result == CSV_ROW)
    {
        Step(row);
    }
    else
    {
        /* 終わったか、決まりと違う行があった */
    }
    return result;
}

int main(void)
{
    Csv_Result result;
    uint32_t i;
    int status;

    smart_unlock_model_initialize();
    result = Csv_SkipHeader();
    (void)puts("lock,fault,deny,motion,state"); /* 出なければ、比べる側で落ちる */
    for (i = 0U; i < CSV_MAX_ROWS; i++)
    {
        if (result == CSV_ROW)
        {
            result = ReadAndStep();
        }
        else
        {
            /* もう動かさない */
        }
    }
    status = EXIT_SUCCESS;
    if (result != CSV_END)
    {
        (void)fprintf(stderr, "codegen_csv: 入力が、決まりと違う\n"); /* 終わりの番号でも分かる */
        status = CSV_BAD_INPUT;
    }
    else
    {
        /* 最後まで読めた */
    }
    return status;
}

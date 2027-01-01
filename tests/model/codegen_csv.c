/* モデルから生成した C に、入力の CSV を1周期ずつ入れ、出力の CSV を書く（比較用。ECU には載せない）。
 * 入出力の形は smart_unlock_csv.c と同じ。値の意味は cases.py。モデルの値が CSV の値なので、置き換えはない */
#include "smart_unlock_model.h"

#include <stdio.h>
#include <stdlib.h>

#include "csv_row.h"

#define ROW_FORMAT ("%u,%u,%u,%u,%u\n")
#define TEXT_BAD_INPUT ("codegen_csv: 入力が、決まりと違う\n")

/* 1周期動かし、出力を1行書く */
void Csv_Step(Csv_Row row)
{
    smart_unlock_model_U.request = (uint8_T)row.request;
    smart_unlock_model_U.door = (uint8_T)row.door;
    smart_unlock_model_U.speed = (uint8_T)row.speed;
    smart_unlock_model_step();
    /* 出なければ、比べる側で落ちる */
    (void)printf(ROW_FORMAT, smart_unlock_model_Y.lock, smart_unlock_model_Y.fault, smart_unlock_model_Y.deny,
                 smart_unlock_model_Y.motion, smart_unlock_model_Y.state);
}

int main(void)
{
    Csv_Result result;
    int status;

    smart_unlock_model_initialize();
    result = Csv_Run();
    status = EXIT_SUCCESS;
    if (result != CSV_END)
    {
        (void)fprintf(stderr, TEXT_BAD_INPUT); /* 終わりの番号でも分かる */
        status = CSV_BAD_INPUT;
    }
    else
    {
        /* 最後まで読めた */
    }
    return status;
}

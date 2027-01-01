/* モデルとの比較用の、入力の CSV を1行ずつ読み、1周期ずつ動かす道具。列は request,door,speed。値の意味は
 * cases.py */
#ifndef CSV_ROW_H
#define CSV_ROW_H

#include <stdint.h>

#define CSV_BAD_INPUT (2)  /* 入力が決まりと違うときの、終わりの番号 */
#define CSV_REQUEST (1U)   /* 要求あり。要求の値の上限でもある */
#define CSV_DOOR_OPEN (2U) /* ドアの値の上限 */
#define CSV_SPEED_UNKNOWN (254U)

typedef enum
{
    CSV_ROW = 0, /* 1行読めた */
    CSV_END,     /* 終わり */
    CSV_BAD      /* 決まりと違う行 */
} Csv_Result;

typedef struct
{
    uint32_t request;
    uint32_t door;
    uint32_t speed;
} Csv_Row;

/* 1周期動かし、出力を1行書く処理。中身は、使う側（codegen_csv.c・smart_unlock_csv.c）が書く */
void Csv_Step(Csv_Row row);

/* 出力の見出しを書き、入力の終わりまで Csv_Step を呼ぶ。最後まで読めたら CSV_END */
Csv_Result Csv_Run(void);

#endif

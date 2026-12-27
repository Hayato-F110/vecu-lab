/* モデルとの比較用の、入力の CSV を1行ずつ読む道具。列は request,door,speed。値の意味は cases.py */
#ifndef CSV_ROW_H
#define CSV_ROW_H

#include <stdint.h>

#define CSV_MAX_ROWS (1000000U) /* 読む行の上限。試験の入力は、これよりずっと短い */
#define CSV_BAD_INPUT (2)       /* 入力が決まりと違うときの、終わりの番号 */
#define CSV_DOOR_OPEN (2U)      /* ドアの値の上限 */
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

/* 見出しの1行を読み飛ばす。なければ CSV_BAD */
Csv_Result Csv_SkipHeader(void);
Csv_Result Csv_Read(Csv_Row *row);

#endif

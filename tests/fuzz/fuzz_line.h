/* 入力の行のファジング：起きてほしい出来事の並びを決める所（fuzz_expect.c）。ECU の解析とは別に書く */
#ifndef FUZZ_LINE_H
#define FUZZ_LINE_H

#include <stddef.h>

#include "Std_Types.h"

#define LINE_MAX_TICKS (10000U) /* 1行で進めてよい周期の数 */
#define LINE_BAD_VALUE (255U)   /* 読めない値は、どの型にもないこの値にして、RTE に断らせる */
#define LINE_MAX_EVENTS (65536U)
#define NEW_LINE ((uint8_t)'\n')

/* 出来事。下の16ビットに、値か周期の数を入れる */
#define LINE_SET (0x10000U)  /* io の番号を、この倍数で足す */
#define LINE_VALUE (0xFFFFU) /* 値の所だけを取り出す */
#define LINE_TICKS (0x100000U)
#define LINE_REFUSED (0x200000U)
#define LINE_STOPPED (0x400000U)

typedef struct
{
    uint32_t events[LINE_MAX_EVENTS];
    uint32_t count;
} FuzzLine_Log;

void FuzzLine_Add(FuzzLine_Log *log, uint32_t event);

/* 時計の行も受けるかを決める。FuzzLine_Expect の前に呼ぶ */
void FuzzLine_TakeTicks(uint8_t takes);

/* 1行（改行を除く）で、起きてほしいことを足す */
void FuzzLine_Expect(const uint8_t *line, size_t length, FuzzLine_Log *log);

/* 偽の RTE が受け取る値か。0 と 1 だけ */
uint8_t FuzzLine_IsAccepted(uint32_t value);

#endif

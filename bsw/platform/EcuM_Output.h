/* 標準出力に行を書く所。EcuM*.c だけが使う（io と event の行は、IoHwAb.h と Dem.h から） */
#ifndef ECUM_OUTPUT_H
#define ECUM_OUTPUT_H

#include "Std_Types.h"

/* 読まれなくても待たされないようにする。書き始める前に1回だけ呼ぶ */
Std_ReturnType EcuMOutput_Init(void);

/* 書けなかった出力の値を、書けるようになったら書く。毎周期の最後に呼ぶ */
void EcuMOutput_MainFunction(void);

void EcuMOutput_Ready(void);
void EcuMOutput_Done(uint32_t tick);

#endif

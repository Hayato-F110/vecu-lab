/* 標準入力の行を読んで動かす所。EcuM.c だけが使う */
#ifndef ECUM_INPUT_H
#define ECUM_INPUT_H

#include "Std_Types.h"

/* 届いている分だけを読む。manual なら、tick の行も受ける。入力が閉じたか quit が来たら FALSE */
uint8_t EcuMInput_Read(uint8_t manual);

/* 1周期を動かす（EcuM.c） */
void EcuM_RunOneTick(void);

#endif

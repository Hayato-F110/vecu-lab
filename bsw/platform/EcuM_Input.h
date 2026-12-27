/* 標準入力の行を読んで動かす所。EcuM.c だけが使う */
#ifndef ECUM_INPUT_H
#define ECUM_INPUT_H

#include "Std_Types.h"

/* 届いている分だけを読む。manual なら、tick の行も受ける。入力が閉じたか quit が来たら false */
bool EcuMInput_Read(bool manual);

/* 1周期を動かす（EcuM.c） */
void EcuM_RunOneTick(void);
/* 標準出力に、書いた分を出し切る（EcuM.c） */
void EcuM_Flush(void);

#endif

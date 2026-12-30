/* 起動のときの、部品の準備。EcuM.c だけが使う */
#ifndef ECUM_PREPARE_H
#define ECUM_PREPARE_H

#include "Std_Types.h"

/* 部品を全部準備する。1つでも失敗したら、理由を標準エラーに書いて FALSE。
 * manual なら、保存を裏で進めず、その場で終える */
uint8_t EcuMPrepare_All(uint8_t manual);
/* 起動できない理由を、標準エラーに書く */
void EcuMPrepare_Complain(const char *reason);

#endif

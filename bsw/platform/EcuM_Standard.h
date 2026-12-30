/* 標準入力・標準出力・標準エラーが閉じたまま起動したときの守り。EcuM.c だけが使う */
#ifndef ECUM_STANDARD_H
#define ECUM_STANDARD_H

#include "Std_Types.h"

/* 0〜2番のうち、閉じている番号を /dev/null で埋める。できなければ false。
 * ほかのファイルや CAN の口を開く前に呼ぶ */
uint8_t EcuMStandard_Fill(void);

#endif

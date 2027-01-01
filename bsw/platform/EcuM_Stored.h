/* 起動のときの、電源を切っても残す値（鍵とカウンター）の準備。EcuM.c だけが使う。
 * どれも、できなければ、理由を標準エラーに出して FALSE */
#ifndef ECUM_STORED_H
#define ECUM_STORED_H

#include "Std_Types.h"

/* 保存先の錠を取り、保存のプロセスを作る。鍵を読む前に呼ぶ（SWR-047・SWR-048）。
 * waits なら、頼んだ所で保存の終わりを待つ */
uint8_t EcuMStored_StartSaving(uint8_t waits);
/* メモリーの中を見せない設定にしてから、鍵とカウンターを読む */
uint8_t EcuMStored_Read(void);

#endif

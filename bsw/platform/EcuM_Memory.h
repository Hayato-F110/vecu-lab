/* 鍵を持っている間、メモリーの中を見せない設定（SWR-047）。EcuM.c と EcuM_Stored.c が使う */
#ifndef ECUM_MEMORY_H
#define ECUM_MEMORY_H

#include "Std_Types.h"

/* 異常終了の記録（core）を取らせず、ほかのプロセスに中をのぞかせない。できなければ FALSE。鍵を読む前に呼ぶ */
uint8_t EcuMMemory_Hide(void);
/* 元の設定に戻す。鍵を全部消してから呼ぶ */
void EcuMMemory_Show(void);

#endif

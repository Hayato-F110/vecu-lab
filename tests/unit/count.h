/* 単体テスト用：呼ばれた回数と、試験が使うカウンターを数える。上限まで来たら、0 に戻さずテストを落とす */
#ifndef COUNT_H
#define COUNT_H

#include "Std_Types.h"

/* 1つ足す */
void Count_Up(uint32_t *number);

/* 今の値を返し、次の値にする。フレームのカウンターは、同じ値を2回使わない */
uint64_t Count_Take(uint64_t *next);

/* 時計を進める。32 ビットの時計は、わざと一周させる（製品の Os_AdvanceTick と同じ） */
void Count_Advance(uint32_t *tick, uint32_t ticks);

#endif

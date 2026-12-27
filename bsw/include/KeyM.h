/* 鍵の更新（SWR-030〜SWR-037。AUTOSAR の KeyM に当たる）。
 * 中身は [替える鍵の番号 1][0 が7つ][新しい鍵 16] */
#ifndef KEY_M_H
#define KEY_M_H

#include "Std_Types.h"

#define KEYM_UPDATE_LENGTH (24U)
#define KEYM_STATUS_LENGTH (8U) /* 受け入れた更新のカウンター */

/* 起動のとき、鍵を読んだ直後に1回呼ぶ。持っている鍵のどれか2つが同じ値なら E_NOT_OK（SWR-037）で、
 * first・second に、その2つの鍵の番号を入れる */
Std_ReturnType KeyM_Init(uint8_t *first, uint8_t *second);
/* 認証に通ったとき（保存の前）に呼ぶ。受けた時点の車の状態を覚える */
void KeyM_OnArrival(uint8_t messageIndex);
/* 認証に通り、カウンターを保存したあとに呼ぶ。中身が決まりと違えば E_NOT_OK */
Std_ReturnType KeyM_OnUpdate(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);

#endif

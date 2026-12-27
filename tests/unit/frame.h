/* 単体テスト用：CAN のフレームの組み立てと読み取り。
 * 形は docs/standard/02-requirements.md の「フレームの形」。CAN ID とメッセージの番号には、同じ値を使う */
#ifndef FRAME_H
#define FRAME_H

#include "Std_Types.h"

#define KEYM_KEY_AT (8U) /* 鍵の更新の中身で、新しい鍵が始まる位置（docs/standard/02-requirements.md） */

/* カウンターが counter のフレームを作る。challenge（問い）が NULL なら、問いを使わないメッセージ */
void Frame_Make(uint8_t *frame, uint32_t id, uint64_t counter, const uint8_t *key, const uint8_t *payload,
                uint32_t length, const uint8_t *challenge);

/* 問いを使わないフレームを読む。認証に通らなければ E_NOT_OK */
Std_ReturnType Frame_Read(const uint8_t *frame, uint32_t id, const uint8_t *key, uint8_t *payload,
                          uint32_t length);

#endif

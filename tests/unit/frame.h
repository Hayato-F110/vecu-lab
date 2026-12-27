/* 単体テスト用：CAN のフレームの組み立てと読み取り。
 * 形は docs/standard/02-requirements.md の「フレームの形」。CAN ID とメッセージの番号には、同じ値を使う */
#ifndef FRAME_H
#define FRAME_H

#include "Std_Types.h"

#define KEYM_KEY_AT (8U) /* 鍵の更新の中身で、新しい鍵が始まる位置（docs/standard/02-requirements.md） */

/* 1つのメッセージ */
typedef struct
{
    uint64_t counter;         /* 作るときだけ使う */
    const uint8_t *payload;   /* 作るときだけ使う */
    const uint8_t *challenge; /* 問い。NULL なら、問いを使わないメッセージ */
    uint32_t id;
    uint32_t length; /* 中身の長さ */
} Frame_Message;

/* 読むときの、置き場と中身の長さ */
typedef struct
{
    uint8_t *payload;
    uint32_t id;
    uint32_t length;
} Frame_Reading;

/* フレームを作る */
void Frame_Make(uint8_t *frame, const uint8_t *key, Frame_Message message);

/* 問いを使わないフレームを読む。認証に通らなければ E_NOT_OK */
Std_ReturnType Frame_Read(const uint8_t *frame, const uint8_t *key, Frame_Reading reading);

#endif

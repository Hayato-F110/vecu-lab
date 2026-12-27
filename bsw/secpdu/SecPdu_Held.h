/* 認証に通ったフレームの、保存を待つ列。SecPdu.c だけが使う。
 * 列を進める SecPdu_MainFunction と、鍵を替えたときの SecPdu_DropHeld は、SecPdu.h にある */
#ifndef SECPDU_HELD_H
#define SECPDU_HELD_H

#include "Std_Types.h"

/* 起動のとき、列を空にする */
void SecPduHeld_Init(void);
/* 起動のとき、保存してあったカウンターを入れる */
void SecPduHeld_SetCounter(uint8_t messageIndex, uint64_t counter);
/* 受け入れた（待っている・待つ間に捨てたものも含む）いちばん大きいカウンター。これ以下は再送とみなす */
uint64_t SecPduHeld_GetLast(uint8_t messageIndex);
/* 認証に通ったフレームを列に入れ、カウンターの保存を頼む。payload は BSW_MAX_PAYLOAD バイト */
void SecPduHeld_Add(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);
/* 使い終わった中身を消す */
void SecPdu_Wipe(uint8_t *data, uint32_t length);

#endif

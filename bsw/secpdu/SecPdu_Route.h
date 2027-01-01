/* 認証に通ったメッセージの、役割ごとの行き先を選ぶ。SecPdu_Held.c だけが使う */
#ifndef SECPDU_ROUTE_H
#define SECPDU_ROUTE_H

#include "Std_Types.h"

/* 中身を、役割ごとの行き先に渡す。カウンターを保存できてから呼ぶ */
Std_ReturnType SecPduRoute_Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);
/* SWC へ渡すメッセージか */
uint8_t SecPduRoute_IsForSwc(uint8_t messageIndex);
/* 届いた時点で決めることがある行き先に、届いたことを伝える */
void SecPduRoute_NotifyArrival(uint8_t messageIndex);
/* 認証に通り、再送でもない。SWC へ渡すメッセージなら、送り手が動いていると伝える。保存の前に呼ぶ */
void SecPduRoute_NotifyAlive(uint8_t messageIndex);
/* 番号を保存できず、中身を使えない。開始の合図なら、答えが来ないのは送り手のせいでないと伝える */
void SecPduRoute_NotifyUnanswered(uint8_t messageIndex);

#endif

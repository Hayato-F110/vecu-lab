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

#endif

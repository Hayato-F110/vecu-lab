/* 認証に通ったメッセージの、役割ごとの行き先を選ぶ。SecPdu_Held.c だけが使う */
#ifndef SECPDU_ROUTE_H
#define SECPDU_ROUTE_H

#include "Std_Types.h"

/* 中身を、役割ごとの行き先に渡す。カウンターを保存できてから呼ぶ。
 * E_NO_DATA は、中身は正しいが、この ECU の都合で問いを返せなかった（理由は記録ずみ） */
Std_ReturnType SecPduRoute_Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload);
/* SWC へ渡すメッセージか */
uint8_t SecPduRoute_IsForSwc(uint8_t messageIndex);
/* 届いた時点で決めることがある行き先に、届いたことを伝える */
void SecPduRoute_NotifyArrival(uint8_t messageIndex);
/* 起動のとき、保存してあったカウンターを入れる */
void SecPduRoute_SetSeen(uint8_t messageIndex, uint64_t counter);
/* 起動してから初めて認証に通った番号か。フレームごとに1回だけ呼ぶ */
uint8_t SecPduRoute_IsFirstSeen(uint8_t messageIndex, uint64_t counter);
/* 認証に通った。初めての番号で、SWC へ渡すメッセージなら、送り手が動いていると伝える。保存の前に呼ぶ */
void SecPduRoute_NotifyAlive(uint8_t messageIndex, uint8_t firstSeen);
/* 番号を保存できないか、間に合わない。初めての番号の開始の合図なら、答えが来ないのは送り手のせいでないと
 * 伝える */
void SecPduRoute_NotifyUnanswered(uint8_t messageIndex, uint8_t firstSeen);

#endif

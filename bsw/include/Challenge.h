/* 1回だけ使える値「問い」の管理（SWR-020〜SWR-023。SecOC の新しさの値の管理 FVM に当たる）。
 * 番号は、どれも COMMAND のメッセージの番号 */
#ifndef CHALLENGE_H
#define CHALLENGE_H

#include "Std_Types.h"

#define CHALLENGE_LENGTH (8U)

void Challenge_Init(void);
/* 1周期に1回、送り手でも受け手でも必ず呼ぶ。送り手の待ち時間切れを見て、受け手の期限の切れた問いを片付ける。
 * 呼ばないと、時計が一周したあとに、古い問いが有効に戻る */
void Challenge_MainFunction(void);
/* 送り手 */
Std_ReturnType Challenge_Request(uint8_t commandIndex, const uint8_t *payload);
void Challenge_OnArrival(uint8_t commandIndex); /* 問いが届いた。時間内かは、ここで決める */
void Challenge_OnChallenge(uint8_t commandIndex, const uint8_t *challenge); /* 保存できた。答える */
/* 届いた問いを渡せなかった（保存の失敗・遅れ、鍵の交換）。待ち時間の数え方を戻す */
void Challenge_OnLost(uint8_t commandIndex);
/* 受け手。OnStart は、この ECU の都合（乱数・送信の失敗）で問いを出せなければ E_NO_DATA を返す */
Std_ReturnType Challenge_OnStart(uint8_t commandIndex, const uint8_t *payload);
uint8_t Challenge_GetValid(uint8_t commandIndex, uint8_t *challenge);
void Challenge_Use(uint8_t commandIndex);

#endif

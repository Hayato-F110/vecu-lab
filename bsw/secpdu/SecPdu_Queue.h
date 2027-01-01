/* カウンターの保存を待つフレームの、届いた順の列。SecPdu_Held.c だけが使う */
#ifndef SECPDU_QUEUE_H
#define SECPDU_QUEUE_H

#include "Std_Types.h"

void SecPduQueue_Init(void);
/* 列の最後に、メッセージの番号を足す */
void SecPduQueue_Add(uint8_t messageIndex);
uint8_t SecPduQueue_IsEmpty(void);
/* いちばん先に届いたメッセージの番号。空のときの値は、使わない */
uint8_t SecPduQueue_GetFirst(void);
void SecPduQueue_RemoveFirst(void);

#endif

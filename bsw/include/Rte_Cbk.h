/* 生成した RTE が、下の層から呼ばれる入口。SWC が使う口は Rte.h */
#ifndef RTE_CBK_H
#define RTE_CBK_H

#include "Std_Types.h"

/* 受け渡す値を、設定の初めの値にする。ほかの Rte_ の関数より先に、1回呼ぶ */
void Rte_Start(void);
Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
/* 認証に通った新しい値が届いたのに、渡せない。前の値を信じ続けないよう「分からない」にさせる */
void Rte_OnMessageLost(uint8_t messageIndex);
Std_ReturnType Rte_OnIo(uint8_t ioIndex, uint8_t value);

#endif

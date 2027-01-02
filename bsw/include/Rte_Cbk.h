/* 生成した RTE が、下の層から呼ばれる入口。SWC が使う口は Rte.h */
#ifndef RTE_CBK_H
#define RTE_CBK_H

#include "Std_Types.h"

/* 受け渡す値を、設定の初めの値にする。ほかの Rte_ の関数より先に、1回呼ぶ */
void Rte_Start(void);
Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
/* 認証に通った新しい値が届いたのに、渡せない。前の値を信じ続けないよう「分からない」にさせる */
void Rte_OnMessageLost(uint8_t messageIndex);
/* 相手は動いている：認証に通った新しいフレームが届いたか、届かないのがこの ECU の都合だと分かった。
 * 「届かない」の知らせだけを止める。値の古さは変えない */
void Rte_OnMessageArrived(uint8_t messageIndex);
Std_ReturnType Rte_OnIo(uint8_t ioIndex, uint8_t value);
/* ECU が止まっていて、周期の番号だけを count 進めた（SWR-049）。進めた直後、入力を読む前に呼ぶ。
 * 「届かない」までの時間に、止まっていた分を入れない（SWR-050・SWR-051）。値の古さには入れる */
void Rte_OnCyclesSkipped(uint32_t count);

#endif

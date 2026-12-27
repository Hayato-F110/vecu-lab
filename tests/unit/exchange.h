/* 単体テスト用：問いのやり取りをする3つ1組のメッセージ（要求・開始の合図・問い）の設定。
 * 3つを続けて並べ、first に、組の先頭（要求）の番号を渡す */
#ifndef EXCHANGE_H
#define EXCHANGE_H

#include "Bsw_Cfg.h"

#define EXCHANGE_KEY (1U)    /* 組の3つを守る鍵の番号 */
#define EXCHANGE_LENGTH (8U) /* 組の3つの、中身の長さ */

#define EXCHANGE_MESSAGE(text, id, tx, part, first, timeout)                                                 \
    {.name = (text),                                                                                         \
     .canId = (id),                                                                                          \
     .dataId = (id),                                                                                         \
     .keyId = EXCHANGE_KEY,                                                                                  \
     .payloadLength = EXCHANGE_LENGTH,                                                                       \
     .isTx = (tx),                                                                                           \
     .role = (part),                                                                                         \
     .commandIndex = (first),                                                                                \
     .startIndex = (first) + 1U,                                                                             \
     .challengeIndex = (first) + 2U,                                                                         \
     .timeoutTicks = (timeout)}

#endif

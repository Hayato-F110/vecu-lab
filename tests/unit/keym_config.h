/* 鍵の更新のテスト（test_keym.c）の設定。1つのプログラムで、解錠の要求の送り手と受け手の両方を持つ */
#ifndef KEYM_CONFIG_H
#define KEYM_CONFIG_H

#include "exchange.h"

#define UNLOCK_KEY (1U)
#define UPDATE_KEY (2U)
#define CMD_ID (0x120U)
#define START_ID (0x121U)
#define CHALLENGE_ID (0x122U)
#define UPDATE_ID (0x130U)
#define STATUS_ID (0x132U)
#define LENGTH (8U)
#define SMALL_FRAME (32U)
#define UPDATE_FRAME (48U)
#define TIMEOUT (20U)

_Static_assert(UNLOCK_KEY == (EXCHANGE_KEY), "UNLOCK_KEY の値");
_Static_assert(LENGTH == (EXCHANGE_LENGTH), "LENGTH の値");

enum
{
    A_CMD,
    A_START,
    A_CHALLENGE,
    B_CMD,
    B_START,
    B_CHALLENGE,
    UPDATE,
    STATUS,
    MESSAGES
};

#endif

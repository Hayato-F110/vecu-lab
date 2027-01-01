/* 保存のプロセスとやり取りする、頼みごとと返事の形。1回送った分が、1回で届く口（SOCK_SEQPACKET）を通る */
#ifndef NVM_MESSAGE_H
#define NVM_MESSAGE_H

#include <stddef.h>

#include "Std_Types.h"

#define NVM_REQUEST_LENGTH (12U) /* 番号 2・最初に書く欄 1・書く欄の数 1・値 8 */
#define NVM_REPLY_LENGTH (11U)   /* 番号 2・書けた欄の数 1・値 8 */

typedef struct
{
    uint16_t blockId;
    uint8_t first; /* 最初に書く欄 */
    uint8_t count; /* 書く欄の数 */
    uint64_t value;
} NvM_SaveRequest;

typedef struct
{
    uint16_t blockId;
    uint8_t written; /* 書けた欄の数。頼んだ数より少なければ、途中で失敗した */
    uint64_t value;
} NvM_SaveReply;

/* bytes は、NVM_REQUEST_LENGTH・NVM_REPLY_LENGTH バイト */
void NvMMessage_PackRequest(uint8_t *bytes, NvM_SaveRequest request);
void NvMMessage_PackReply(uint8_t *bytes, NvM_SaveReply reply);
/* 長さが違うか、欄の番号・数が範囲の外なら FALSE */
uint8_t NvMMessage_UnpackRequest(NvM_SaveRequest *request, const uint8_t *bytes, size_t length);
/* 長さが違えば FALSE。中身が頼んだとおりかは、頼んだ側が確かめる */
uint8_t NvMMessage_UnpackReply(NvM_SaveReply *reply, const uint8_t *bytes, size_t length);

#endif

/* 保存のプロセスへの頼みごとを組み立てる。test_nvm_reply.c と test_nvm_worker.c が使う */
#ifndef SAVE_REQUEST_H
#define SAVE_REQUEST_H

#include "NvM_Message.h"
#include "Std_Types.h"

#define REQUEST_BLOCK (7U) /* 組み立てる頼みごとの番号。ほかの番号にするときは、受け取ってから替える */
#define BOTH_SLOTS (2U)    /* 欄は2つ。両方に書く頼みごとと、両方に書けた返事の数 */
#define PORT_ENDS (2U)     /* 口は2つで1組 */

NvM_SaveRequest Request_Make(uint8_t first, uint8_t count, uint64_t value);
/* 保存のプロセスの返事を組み立てる */
NvM_SaveReply Reply_Make(uint16_t blockId, uint8_t written, uint64_t value);
/* 2つの頼みごとが、全部の欄で同じか */
void Request_ExpectSame(NvM_SaveRequest expected, NvM_SaveRequest actual);

#endif

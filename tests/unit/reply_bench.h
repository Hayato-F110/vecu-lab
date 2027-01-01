/* 保存のプロセスを作る所の代役。test_nvm_reply.c が、保存のプロセスの側の口から返事を送る */
#ifndef REPLY_BENCH_H
#define REPLY_BENCH_H

#include <stddef.h>

#include "NvM_Message.h"
#include "NvM_Port.h"
#include "Std_Types.h"

#define BLOCKS (2U) /* 保存のプロセスの数。並びは Bsw_Messages と同じ */
#define WORKER (0U) /* REQUEST_BLOCK を保存する役 */
#define OTHER_WORKER (1U)

/* 始めた数を 0 に戻す。次の NvM_Start の前に呼ぶ */
void Worker_Forget(void);
/* 保存のプロセスが終わったことにするか */
void Worker_SetEnded(uint8_t ended);
/* 保存のプロセスの側の口 */
NvM_Port Worker_Port(uint32_t worker);
/* 保存のプロセスの側の口を閉じる。もう閉じていてもよい */
void Worker_Close(uint32_t worker);
/* reply のバイトの後ろに 0 を足した並びの、先頭から length バイトを送る */
void Worker_Send(uint32_t worker, NvM_SaveReply reply, size_t length);

#endif

/* 差し替えた関数の側（nvm_calls.c・nvm_waits.c）の、中どうしの入口。テストは nvm_bench.h を使う */
#ifndef NVM_CALLS_H
#define NVM_CALLS_H

#include <stddef.h>
#include <stdint.h>

/* 差し替えの動きを、初めの状態に戻す */
void Calls_Reset(void);
void Waits_Reset(void);
/* 書く値が、止めておく値なら待つ */
void Waits_HoldValue(const uint8_t *data, size_t length);

#endif

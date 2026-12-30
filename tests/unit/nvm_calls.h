/* 差し替えた関数の側（nvm_calls.c・nvm_files.c・nvm_waits.c）の、中どうしの入口。テストは nvm_bench.h を使う
 */
#ifndef NVM_CALLS_H
#define NVM_CALLS_H

#include <stddef.h>
#include <sys/stat.h>

#include "Std_Types.h"

/* 差し替えの動きを、初めの状態に戻す */
void Calls_Reset(void);
void Files_Reset(void);
void Waits_Reset(void);
/* 開いているものの名前：鍵のフォルダ・カウンターのフォルダ・ふつうのファイル */
const char *Files_Name(struct stat status);
uint8_t Files_IsFolder(struct stat status);
void Files_PutLink(const char *path);
/* 書く値が、止めておく値なら待つ */
void Waits_HoldValue(const uint8_t *data, size_t length);

#endif

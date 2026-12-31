/* 差し替えた関数の側（nvm_calls.c・nvm_files.c・nvm_serve.c）の、中どうしの入口。テストは nvm_bench.h を使う
 */
#ifndef NVM_CALLS_H
#define NVM_CALLS_H

#include <stddef.h>
#include <sys/stat.h>

#include "Std_Types.h"

/* 差し替えの動きを、初めの状態に戻す */
void Calls_Reset(void);
void Files_Reset(void);
void Serve_Reset(void); /* 保存の口も作り直す。環境変数を決めたあとに呼ぶ */
/* 開いているものの名前：鍵のフォルダ・カウンターのフォルダ・ふつうのファイル */
const char *Files_Name(struct stat status);
bool Files_IsFolder(struct stat status);
void Files_PutLink(const char *path);
/* 呼び出しの数に入れずに閉じる */
int Calls_CloseUncounted(int file);

#endif

/* 不揮発メモリーのテストの、差し替えと道具。ファイルを書く関数を差し替え（リンカーの --wrap）、
 * 呼ぶ順番と対象を見る・途中で止める・失敗させる */
#ifndef NVM_BENCH_H
#define NVM_BENCH_H

#include "Std_Types.h"

#define BLOCK (7U)
#define NO_STEP (99U)    /* どの呼び出しでもない番号 */
#define SECOND_AT (4096) /* 2つ目の欄が始まる位置 */
#define COUNTER_FILE_LENGTH (4112)

_Static_assert(COUNTER_FILE_LENGTH == (SECOND_AT + 16), "COUNTER_FILE_LENGTH の値");

/* 仮のフォルダを作る。main が、最初に1回だけ呼ぶ */
Std_ReturnType Bench_Prepare(void);
/* 差し替えの動きを、初めの状態に戻す */
void Bench_Reset(void);

/* 呼び出しを数え始める・やめる。数える間だけ、下の設定が働く */
void Arm(void);
void Disarm(void);
void Bench_SetFailAt(uint32_t step);     /* この番号の呼び出しを失敗させる */
void Bench_SetStopBefore(uint32_t step); /* この番号の呼び出しの直前で、プロセスを終わらせる */
void Bench_SetStopAfter(uint32_t step);  /* 直後で終わらせる */
void Bench_SetHalfWrite(uint8_t half);   /* 書き込みの途中で終わらせる */
void Bench_SetFolderSyncFails(uint8_t fails);
/* 仮のファイルを消した直後に、その名前へ、target を指すリンクを置く。NULL なら置かない */
void Bench_SetLinkAfterUnlink(const char *target);
const char *Bench_Calls(void); /* 呼んだ順の、関数と対象 */
uint32_t Bench_FolderSyncs(void);

/* 裏の処理が、値 value を書く所で待つ・待つのをやめる */
void Bench_Hold(uint64_t value);
void Bench_Release(void);
/* 起こされた裏の処理を、止める合図（NvM_Stop）のあとまで待たせる */
void Bench_WakeLate(void);

const char *Bench_Folder(void);
const char *Bench_KeyFolder(void);
const char *Bench_KeyPath(void);
const char *Bench_CounterPath(void);

/* ファイルの1ビットを変える。bit は、offset から数える */
void Bench_FlipBit(const char *path, uint32_t offset, uint32_t bit);
/* 子プロセスで Bench_ActInChild を動かし、途中で止まったことを確かめる */
void Bench_StopInChild(void);
void Bench_ActInChild(void); /* 中身は、試験の側（test_nvm.c・test_nvm_key.c）が書く */

#endif

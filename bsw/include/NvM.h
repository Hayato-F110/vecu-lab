/* 電源を切っても残す値。ファイルで真似る */
#ifndef NVM_H
#define NVM_H

#include "Std_Types.h"

/* 保存先を、この ECU だけが使う印（錠）を取る。前の保存が終わるまで、最長5秒待つ（SWR-048）。
 * E_NO_DATA は、保存先のフォルダを使えない。E_NOT_OK は、錠を取れない。NvM_Start より前に呼ぶ */
Std_ReturnType NvM_Lock(void);
void NvM_Unlock(void);
/* 保存のプロセスを、設定のメッセージごとに1つ作る。作った時点のメモリーが写るので、鍵を読む前に呼ぶ（SWR-047）。
 * waits なら、頼んだ所で保存の終わりを待つ（手で時計を進める試験だけ） */
Std_ReturnType NvM_Start(uint8_t waits);
/* 頼まれた保存を終えてから、プロセスを終わらせる。約2秒で終わらなければ、諦めて E_NOT_OK。
 * 始められなかったときも呼ぶ */
Std_ReturnType NvM_Stop(void);
/* NvM_Start のあとに呼ぶ */
Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value); /* 工場出荷の状態（なし）は E_NO_DATA */
/* 終わるまで待つ保存。起動のときに使う。ファイルがなければ作る */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value);
/* 待たない保存。頼んだあと、NvM_GetStatus が NVM_BUSY でなくなるまで、同じ番号を頼まない。
 * both なら、2つの欄の両方に書く（あとで片方が壊れても、前の値に戻らない） */
typedef enum
{
    NVM_FAILED = 0,
    NVM_DONE,
    NVM_BUSY
} NvM_Status;

/* NvM_ReadCounter は、NvM_Start の前だけに呼ぶ。保存のスレッドと、置き場所の名前を共用しているため */
Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value); /* 工場出荷の状態（なし）は E_NO_DATA */
/* 終わるまで待つ保存。起動のときに使う。ファイルがなければ作る */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value);
void NvM_RequestCounter(uint16_t blockId, uint64_t value, uint8_t both);
NvM_Status NvM_GetStatus(uint16_t blockId);              /* 最後に頼んだ保存の結果。待たない */
Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key); /* ない・壊れているときは E_NOT_OK */
Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key);

#endif

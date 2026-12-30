/* 電源を切っても残す値。ファイルで真似る */
#ifndef NVM_H
#define NVM_H

#include "Std_Types.h"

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
NvM_Status NvM_GetStatus(uint16_t blockId); /* 最後に頼んだ保存の結果 */
Std_ReturnType NvM_Start(void); /* ここから、頼まれた保存を裏で進める。呼ぶまでは、その場で終える */
void NvM_Stop(void);            /* 途中の保存を終えてから、裏の処理を止める */
Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key); /* ない・壊れているときは E_NOT_OK */
Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key);

#endif

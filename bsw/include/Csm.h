/* 暗号の受付。上の層は鍵の番号だけを知る */
#ifndef CSM_H
#define CSM_H

#include "Csm_Types.h"
#include "Std_Types.h"

Std_ReturnType Csm_Init(void);
void Csm_DeInit(void); /* 鍵を全部消す。このあとは、どの鍵も使えない */
Std_ReturnType Csm_AeadEncrypt(uint8_t keyId, Csm_AeadInput in, Csm_AeadOutput out);
Std_ReturnType Csm_AeadDecrypt(uint8_t keyId, Csm_AeadInput in, uint8_t *output);
/* 新しい鍵を保存し、保存できてから使い始める。失敗したら、前の鍵のまま */
Std_ReturnType Csm_KeyUpdate(uint8_t keyId, const uint8_t *value);
uint8_t Csm_IsKeyEqual(uint8_t keyId, const uint8_t *value);         /* かかる時間から、値を推測させない */
uint8_t Csm_AreKeysEqual(uint8_t firstKeyId, uint8_t secondKeyId);   /* 値を外に出さずに、2つの鍵を比べる */
Std_ReturnType Csm_RandomGenerate(uint8_t *output, uint32_t length); /* 予測できない値 */

#endif

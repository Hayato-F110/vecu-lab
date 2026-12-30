/* 暗号化・認証・再送の検知（SecOC に当たる）。守られたフレームの形は [カウンター 8][暗号文 n][認証タグ 16] */
#ifndef SECPDU_H
#define SECPDU_H

#include "Bsw_Cfg.h"
#include "Csm_Types.h"
#include "Std_Types.h"

#define SECPDU_COUNTER_LENGTH (8U)
#define SECPDU_TAG_LENGTH (16U)
#define SECPDU_OVERHEAD (24U) /* 中身のほかの長さ */
#define SECPDU_MAX_FRAME (64U)

/* 数で書いた長さが、元の値とずれたら、ビルドを止める */
_Static_assert(SECPDU_TAG_LENGTH == CSM_TAG_LENGTH, "認証タグの長さ");
_Static_assert(SECPDU_OVERHEAD == (SECPDU_COUNTER_LENGTH + SECPDU_TAG_LENGTH), "中身のほかの長さ");
_Static_assert(SECPDU_MAX_FRAME == (SECPDU_OVERHEAD + BSW_MAX_PAYLOAD), "フレームの長さの上限");

Std_ReturnType SecPdu_Init(void);
/* 終わるとき、保存を待っている中身（新しい鍵が入ることがある）を、渡さずに消す */
void SecPdu_DeInit(void);
Std_ReturnType SecPdu_Transmit(uint8_t messageIndex, const uint8_t *payload);
void SecPdu_RxIndication(uint32_t canId, const uint8_t *data, uint8_t length);
void SecPdu_MainFunction(void); /* EcuM から、1周期に1回。保存できたフレームを、届いた順に渡す */
/* 鍵が替わった。その鍵で守られ、保存を待っているフレームを、渡さずに捨てさせる */
void SecPdu_DropHeld(uint8_t keyId);
/* 1フレームを守って送る。challenge は認証の計算にだけ含める値（なければ NULL）。Challenge が使う */
Std_ReturnType SecPdu_Send(uint8_t messageIndex, const uint8_t *payload, const uint8_t *challenge);

#endif

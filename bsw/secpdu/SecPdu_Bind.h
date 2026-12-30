/* 守られたフレームの並びと、認証の計算へ渡す値の作り方。送る側と受ける側が、同じものを使う。
 * フレーム：[カウンター 8（ビッグエンディアン）][暗号文 n][認証タグ 16]
 * nonce   ：[data_id 2][0 0][カウンター 8]。メッセージごと・送るごとに必ず違う値になる
 * AAD     ：[can_id 4][data_id 2]。別の CAN ID に付け替えたフレームを断るため
 *           問いを使う要求（BSW_ROLE_COMMAND）は、後ろに [問い 8] を足す。フレームでは送らない */
#ifndef SECPDU_BIND_H
#define SECPDU_BIND_H

#include "Challenge.h"
#include "Csm_Types.h"
#include "Std_Types.h"

#define SECPDU_CAN_ID_LENGTH (4U)
#define SECPDU_DATA_ID_LENGTH (2U)
#define SECPDU_AAD_BASE_LENGTH (6U)
#define SECPDU_AAD_MAX_LENGTH (14U)

_Static_assert(SECPDU_AAD_BASE_LENGTH == (SECPDU_CAN_ID_LENGTH + SECPDU_DATA_ID_LENGTH),
               "問いのない AAD の長さ");
_Static_assert(SECPDU_AAD_MAX_LENGTH == (SECPDU_AAD_BASE_LENGTH + CHALLENGE_LENGTH), "問いのある AAD の長さ");

/* 認証の計算に入れる、毎回ちがう値 */
typedef struct
{
    uint64_t counter;
    const uint8_t *challenge; /* 問い。使わないメッセージは NULL */
} SecPdu_Freshness;

/* フレームとは別に、認証の計算へ渡す値 */
typedef struct
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[SECPDU_AAD_MAX_LENGTH];
    uint32_t aadLength;
} SecPdu_Binding;

/* out には値の写しだけを入れる（ポインターを持たない）。呼んだあと、fresh.challenge の先はなくなってもよい */
void SecPdu_Bind(uint8_t messageIndex, SecPdu_Freshness fresh, SecPdu_Binding *out);
/* 値の下の length バイトを、大きい桁から順に書く */
void SecPdu_PutBigEndian(uint8_t *out, uint64_t value, uint8_t length);
/* 使い終わった中身を消す */
void SecPdu_Wipe(uint8_t *data, uint32_t length);

#endif

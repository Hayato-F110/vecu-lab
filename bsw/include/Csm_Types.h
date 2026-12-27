/* Csm と Crypto が一緒に使う、長さと型 */
#ifndef CSM_TYPES_H
#define CSM_TYPES_H

#include "Std_Types.h"

#define CSM_KEY_LENGTH (16U)
#define CSM_NONCE_LENGTH (12U)
#define CSM_TAG_LENGTH (16U)

typedef struct
{
    const uint8_t *nonce; /* CSM_NONCE_LENGTH バイト。同じ鍵で2回使わない */
    const uint8_t *aad;   /* 暗号化はしないが、改ざんは検知するデータ */
    uint32_t aadLength;
    const uint8_t *input;
    uint32_t inputLength;
    const uint8_t *tag; /* 復号だけが使う。確かめる認証タグ（CSM_TAG_LENGTH バイト） */
} Csm_AeadInput;

/* 暗号化の結果を書く所 */
typedef struct
{
    uint8_t *data; /* 入力と同じ長さ */
    uint8_t *tag;  /* CSM_TAG_LENGTH バイト */
} Csm_AeadOutput;

#endif

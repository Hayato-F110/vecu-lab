/* 受信フレームの外側だけの解析。鍵・保存した値・設定の全体を知らないので、入力だけで結果が決まる */
#ifndef SECPDU_PARSE_H
#define SECPDU_PARSE_H

#include "Bsw.h"

typedef struct
{
    uint32_t canId;
    uint8_t payloadLength;
    bool isTx;
} SecPdu_ParseEntry;

typedef struct
{
    const SecPdu_ParseEntry *entries;
    uint8_t length; /* entries の数 */
} SecPdu_ParseTable;

/* 届いたフレーム。data は length バイト読めること */
typedef struct
{
    const uint8_t *data;
    uint32_t canId;
    uint8_t length;
} SecPdu_Frame;

/* SecPdu_ParseResult.status の値。Rust と同じ1バイトで受け渡すので、enum にしない */
#define SECPDU_PARSE_IGNORED (0U)    /* 受け取るメッセージではない */
#define SECPDU_PARSE_BAD_LENGTH (1U) /* 知っている ID だが、長さが違う */
#define SECPDU_PARSE_OK (2U)

typedef struct
{
    uint64_t counter;     /* OK のときだけ。ほかは 0 */
    uint8_t messageIndex; /* 表の何番目か。IGNORED のときは 0 */
    uint8_t status;       /* SECPDU_PARSE_xxx */
} SecPdu_ParseResult;

/* 中身（カウンター）を読むのは、長さが正しいときだけ */
void SecPdu_Parse(const SecPdu_ParseTable *table, const SecPdu_Frame *frame, SecPdu_ParseResult *result);

#endif

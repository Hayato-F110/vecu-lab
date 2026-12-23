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

typedef enum
{
    SECPDU_PARSE_IGNORED = 0,    /* 受け取るメッセージではない */
    SECPDU_PARSE_BAD_LENGTH = 1, /* 知っている ID だが、長さが違う */
    SECPDU_PARSE_OK = 2
} SecPdu_ParseStatus;

typedef struct
{
    uint64_t counter;     /* OK のときだけ。ほかは 0 */
    uint8_t messageIndex; /* 表の何番目か。IGNORED のときは 0 */
    uint8_t status;       /* SecPdu_ParseStatus */
} SecPdu_ParseResult;

/* data は length バイト読めること。中身（カウンター）を読むのは、長さが正しいときだけ */
void SecPdu_Parse(const SecPdu_ParseEntry *table, uint8_t tableLength, uint32_t canId, const uint8_t *data,
                  uint8_t length, SecPdu_ParseResult *result);

#endif

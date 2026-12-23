/* 受信フレームの外側の解析：ID で探す → 長さを確かめる → カウンターを取り出す。
 * 同じものを Rust で書いた tests/rust/parse.rs と、ファジングで比べている（docs/c-and-rust.md） */
#include "SecPdu_Parse.h"

static uint64_t GetCounter(const uint8_t *data)
{
    uint64_t value = 0U;

    for (uint8_t i = 0U; i < SECPDU_COUNTER_LENGTH; i++)
    {
        value = (value << 8U) | data[i];
    }
    return value;
}

void SecPdu_Parse(const SecPdu_ParseEntry *table, uint8_t tableLength, uint32_t canId, const uint8_t *data,
                  uint8_t length, SecPdu_ParseResult *result)
{
    bool found = false;

    result->counter = 0U;
    result->messageIndex = 0U;
    result->status = (uint8_t)SECPDU_PARSE_IGNORED;
    for (uint8_t i = 0U; (i < tableLength) && (!found); i++)
    {
        if ((!table[i].isTx) && (table[i].canId == canId))
        {
            found = true;
            result->messageIndex = i;
            if (length != (SECPDU_OVERHEAD + table[i].payloadLength))
            {
                result->status = (uint8_t)SECPDU_PARSE_BAD_LENGTH;
            }
            else
            {
                result->status = (uint8_t)SECPDU_PARSE_OK;
                result->counter = GetCounter(data);
            }
        }
    }
}

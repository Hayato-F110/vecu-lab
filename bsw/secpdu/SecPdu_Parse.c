/* 受信フレームの外側の解析：ID で探す → 長さを確かめる → カウンターを取り出す。
 * 同じものを Rust で書いた tests/rust/parse.rs と、ファジングで比べている（docs/c-and-rust.md） */
#include "SecPdu_Parse.h"

static uint64_t GetCounter(const uint8_t *data);

static uint64_t GetCounter(const uint8_t *data)
{
    uint64_t value = 0U;

    for (uint8_t i = 0U; i < SECPDU_COUNTER_LENGTH; i++)
    {
        value = (value << BITS_PER_BYTE) | data[i];
    }
    return value;
}

void SecPdu_Parse(const SecPdu_ParseTable *table, const SecPdu_Frame *frame, SecPdu_ParseResult *result)
{
    bool found = false;

    result->counter = 0U;
    result->messageIndex = 0U;
    result->status = SECPDU_PARSE_IGNORED;
    for (uint8_t i = 0U; (i < table->length) && (!found); i++)
    {
        const SecPdu_ParseEntry *const entry = &table->entries[i];

        if ((!entry->isTx) && (entry->canId == frame->canId))
        {
            found = true;
            result->messageIndex = i;
            if (frame->length != (SECPDU_OVERHEAD + entry->payloadLength))
            {
                result->status = SECPDU_PARSE_BAD_LENGTH;
            }
            else
            {
                result->status = SECPDU_PARSE_OK;
                result->counter = GetCounter(frame->data);
            }
        }
        else
        {
            /* 別のメッセージ。次を見る */
        }
    }
}

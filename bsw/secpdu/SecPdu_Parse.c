/* 受信フレームの外側の解析：ID で探す → 長さを確かめる → カウンターを取り出す。
 * 同じものを Rust で書いた tests/rust/parse.rs と、ファジングで比べている（docs/c-and-rust.md） */
#include "SecPdu_Parse.h"

static uint64_t GetCounter(const uint8_t *data);
static uint8_t FindMessage(SecPdu_ParseTable table, uint32_t canId);

static uint64_t GetCounter(const uint8_t *data)
{
    uint8_t i;
    uint64_t value;

    value = 0U;
    for (i = 0U; (i < SECPDU_COUNTER_LENGTH) && (data != NULL); i++)
    {
        value = (value << BITS_PER_BYTE) | data[i];
    }
    return value;
}

/* 受けるメッセージの中から、ID の合うものを探す。なければ、表の長さを返す */
static uint8_t FindMessage(SecPdu_ParseTable table, uint32_t canId)
{
    uint8_t i;
    uint8_t found;

    found = table.length;
    for (i = 0U; (i < table.length) && (found == table.length); i++)
    {
        const SecPdu_ParseEntry *entry;

        entry = &table.entries[i];
        if ((!entry->isTx) && (entry->canId == canId))
        {
            found = i;
        }
        else
        {
            /* 別のメッセージ。次を見る */
        }
    }
    return found;
}

void SecPdu_Parse(SecPdu_ParseTable table, SecPdu_Frame frame, SecPdu_ParseResult *result)
{
    uint8_t index;

    index = FindMessage(table, frame.canId);
    if (result == NULL)
    {
        /* 書く所がない */
    }
    else if (index >= table.length)
    {
        result->counter = 0U;
        result->messageIndex = 0U;
        result->status = SECPDU_PARSE_IGNORED;
    }
    else
    {
        result->counter = 0U;
        result->messageIndex = index;
        if (frame.length != (SECPDU_OVERHEAD + table.entries[index].payloadLength))
        {
            result->status = SECPDU_PARSE_BAD_LENGTH;
        }
        else
        {
            result->status = SECPDU_PARSE_OK;
            result->counter = GetCounter(frame.data);
        }
    }
}

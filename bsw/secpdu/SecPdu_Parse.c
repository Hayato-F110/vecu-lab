/* 受信フレームの外側の解析：ID で探す → 長さを確かめる → カウンターを取り出す。
 * 同じものを Rust で書いた tests/rust/parse.rs と、ファジングで比べている（docs/c-and-rust.md） */
#include "SecPdu_Parse.h"

#include <stddef.h>

#include "SecPdu.h"

static uint64_t GetCounter(const uint8_t *data);
static uint8_t FindMessage(SecPdu_ParseTable table, uint32_t canId);

static uint64_t GetCounter(const uint8_t *data)
{
    uint64_t value;

    value = 0U;
    if (data != NULL)
    {
        uint8_t i;

        for (i = 0U; i < SECPDU_COUNTER_LENGTH; i++)
        {
            value = (value << BITS_PER_BYTE) | data[i];
        }
    }
    else
    {
        /* 読むものがない */
    }
    return value;
}

/* 受けるメッセージの中から、ID の合うものを探す。なければ、表の長さを返す */
static uint8_t FindMessage(SecPdu_ParseTable table, uint32_t canId)
{
    uint8_t i;
    uint8_t found;

    found = table.length;
    for (i = 0U; i < table.length; i++)
    {
        const SecPdu_ParseEntry *entry;
        bool isFirst;

        entry = &table.entries[i];
        isFirst = (found == table.length) && (!entry->isTx) && (entry->canId == canId);
        if (isFirst == true)
        {
            found = i;
        }
        else
        {
            /* 別のメッセージか、もう見つけた。次を見る */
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
        uint32_t expected;

        result->counter = 0U;
        result->messageIndex = index;
        expected = (uint32_t)SECPDU_OVERHEAD + table.entries[index].payloadLength;
        if (frame.length != expected)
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

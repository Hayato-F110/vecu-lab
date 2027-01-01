/* 頼みごとと返事の、バイトの並べ方。小さい桁から並べる */
#include "NvM_Message.h"

#include <stddef.h>

#include "NvM_Slot.h"

#define ID_LENGTH (2U)
#define VALUE_LENGTH (8U)
#define FIRST_AT (2U)
#define COUNT_AT (3U)
#define REQUEST_VALUE_AT (4U)
#define WRITTEN_AT (2U)
#define REPLY_VALUE_AT (3U)
#define NO_SLOTS (0U)

static void PutNumber(uint8_t *bytes, uint64_t value, uint32_t length);
static uint64_t GetNumber(const uint8_t *bytes, uint32_t length);

static void PutNumber(uint8_t *bytes, uint64_t value, uint32_t length)
{
    uint32_t i;
    uint64_t rest;

    rest = value;
    if (bytes != NULL)
    {
        for (i = 0U; i < length; i++)
        {
            bytes[i] = (uint8_t)(rest & BYTE_MASK);
            rest >>= BITS_PER_BYTE;
        }
    }
    else
    {
        /* 書く場所がない */
    }
}

static uint64_t GetNumber(const uint8_t *bytes, uint32_t length)
{
    uint32_t i;
    uint32_t shift;
    uint64_t value;

    value = 0U;
    if (bytes != NULL)
    {
        for (i = 0U; i < length; i++)
        {
            shift = BITS_PER_BYTE * i;
            value |= (uint64_t)bytes[i] << shift;
        }
    }
    else
    {
        /* 読むものがない */
    }
    return value;
}

void NvMMessage_PackRequest(uint8_t *bytes, NvM_SaveRequest request)
{
    if (bytes != NULL)
    {
        PutNumber(bytes, request.blockId, ID_LENGTH);
        bytes[FIRST_AT] = request.first;
        bytes[COUNT_AT] = request.count;
        PutNumber(&bytes[REQUEST_VALUE_AT], request.value, VALUE_LENGTH);
    }
    else
    {
        /* 書く場所がない */
    }
}

void NvMMessage_PackReply(uint8_t *bytes, NvM_SaveReply reply)
{
    if (bytes != NULL)
    {
        PutNumber(bytes, reply.blockId, ID_LENGTH);
        bytes[WRITTEN_AT] = reply.written;
        PutNumber(&bytes[REPLY_VALUE_AT], reply.value, VALUE_LENGTH);
    }
    else
    {
        /* 書く場所がない */
    }
}

uint8_t NvMMessage_UnpackRequest(NvM_SaveRequest *request, const uint8_t *bytes, size_t length)
{
    uint8_t ok;

    ok = FALSE;
    if ((request != NULL) && (bytes != NULL) && (length == NVM_REQUEST_LENGTH))
    {
        request->blockId = (uint16_t)GetNumber(bytes, ID_LENGTH);
        request->first = bytes[FIRST_AT];
        request->count = bytes[COUNT_AT];
        request->value = GetNumber(&bytes[REQUEST_VALUE_AT], VALUE_LENGTH);
        if ((request->first < NVM_SLOT_COUNT) && (request->count > NO_SLOTS) &&
            (request->count <= NVM_SLOT_COUNT))
        {
            ok = TRUE;
        }
        else
        {
            /* ない欄を頼んでいる */
        }
    }
    else
    {
        /* 途中までしか届いていないか、長すぎる。中身を使わない */
    }
    return ok;
}

uint8_t NvMMessage_UnpackReply(NvM_SaveReply *reply, const uint8_t *bytes, size_t length)
{
    uint8_t ok;

    ok = FALSE;
    if ((reply != NULL) && (bytes != NULL) && (length == NVM_REPLY_LENGTH))
    {
        reply->blockId = (uint16_t)GetNumber(bytes, ID_LENGTH);
        reply->written = bytes[WRITTEN_AT];
        reply->value = GetNumber(&bytes[REPLY_VALUE_AT], VALUE_LENGTH);
        ok = TRUE;
    }
    else
    {
        /* 途中までしか届いていないか、長すぎる。中身を使わない */
    }
    return ok;
}

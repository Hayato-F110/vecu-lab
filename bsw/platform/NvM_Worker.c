/* カウンターを保存する、別のプロセスの本体。ECU とはメモリーを分け合わず、
 * 口（SOCK_SEQPACKET）だけでやり取りする */
#include "NvM_Worker.h"

#include <errno.h>
#include <stddef.h>
#include <string.h>

#include <sys/socket.h>
#include <unistd.h>

#include "NvM_Message.h"
#include "NvM_Port.h"
#include "NvM_Slot.h"
#include "Posix.h"

typedef enum
{
    SERVE_AGAIN = 0,
    SERVE_REQUESTED,
    SERVE_END
} ServeStep;

static ServeStep TakeRequest(NvM_Port port, uint16_t blockId, NvM_SaveRequest *request);
static uint8_t Save(NvM_SaveRequest request);
static uint8_t SendReply(NvM_Port port, NvM_SaveReply reply);

/* 頼みごとを1つ待つ。相手が閉じたか、壊れた頼みごとなら SERVE_END */
static ServeStep TakeRequest(NvM_Port port, uint16_t blockId, NvM_SaveRequest *request)
{
    static uint8_t bytes[NVM_REQUEST_LENGTH];
    ServeStep step;
    ssize_t size;
    size_t length;
    int error;
    uint8_t ok;

    step = SERVE_END;
    errno = 0;
    /* MSG_TRUNC：入りきらない頼みごとを、切り捨てて正しい長さに見せず、本当の長さを返させる */
    size = recv(port.file, bytes, NVM_REQUEST_LENGTH, MSG_TRUNC);
    error = errno;
    if ((request != NULL) && (size > NO_BYTES))
    {
        length = (size_t)size;
        ok = NvMMessage_UnpackRequest(request, bytes, length);
        if ((ok == TRUE) && (request->blockId == blockId))
        {
            step = SERVE_REQUESTED;
        }
        else
        {
            /* 壊れているか、担当の違う頼みごと。何も書かずに終わる */
        }
    }
    else if ((size < NO_BYTES) && (error == EINTR))
    {
        step = SERVE_AGAIN;
    }
    else
    {
        /* 相手が閉じたか、口が壊れた */
    }
    explicit_bzero(bytes, NVM_REQUEST_LENGTH);
    return step;
}

/* 書けた欄の数を返す。1つ失敗したら、もう片方には触らない（確かな欄を残すため） */
static uint8_t Save(NvM_SaveRequest request)
{
    static const NvM_Slot noSlot = {.next = 0U};
    static NvM_Slot slot;
    uint8_t written;
    uint32_t i;
    uint8_t ok;

    slot.blockId = request.blockId;
    slot.next = request.first;
    slot.value = request.value;
    written = 0U;
    ok = TRUE;
    for (i = 0U; i < request.count; i++)
    {
        if (ok == TRUE)
        {
            ok = NvMSlot_Write(&slot);
        }
        else
        {
            /* 前の欄を書けなかった */
        }
        if (ok == TRUE)
        {
            written = (uint8_t)(i + 1U);
            slot.next = NVM_SLOT_COUNT - 1U - slot.next;
        }
        else
        {
            /* 数えない */
        }
    }
    slot = noSlot;
    return written;
}

static uint8_t SendReply(NvM_Port port, NvM_SaveReply reply)
{
    static uint8_t bytes[NVM_REPLY_LENGTH];
    ssize_t size;
    uint8_t ok;

    NvMMessage_PackReply(bytes, reply);
    size = send(port.file, bytes, NVM_REPLY_LENGTH, MSG_NOSIGNAL); /* 相手がいなくても、合図で止まらない */
    if (size == (ssize_t)NVM_REPLY_LENGTH)
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    explicit_bzero(bytes, NVM_REPLY_LENGTH);
    return ok;
}

void NvMWorker_Serve(NvM_Port port, uint16_t blockId)
{
    static const NvM_SaveReply noReply = {.blockId = 0U};
    static const NvM_SaveRequest noRequest = {.blockId = 0U};
    static NvM_SaveRequest request;
    static NvM_SaveReply reply;
    ServeStep step;
    uint8_t canReply;

    canReply = TRUE;
    for (;;) /* 保存のプロセスの主ループ。頼む側が閉じるまで続ける */
    {
        step = TakeRequest(port, blockId, &request);
        if (step == SERVE_REQUESTED)
        {
            reply.blockId = blockId;
            reply.value = request.value;
            reply.written = Save(request);
            canReply = SendReply(port, reply);
        }
        else
        {
            /* 待ち直すか、終わる */
        }
        if ((step == SERVE_END) || (canReply == FALSE))
        {
            break;
        }
        else
        {
            /* 次の頼みごとを待つ */
        }
    }
    request = noRequest;
    reply = noReply;
}

/* 保存のプロセスの返事を、口から読む。形が正しいかまでを見る。頼んだとおりかは、NvM.c が確かめる */
#include "NvM_Reply.h"

#include <errno.h>
#include <stddef.h>
#include <string.h>

#include <sys/socket.h>
#include <unistd.h>

#include "NvM_Message.h"
#include "NvM_Port.h"
#include "Posix.h"
#include "Std_Types.h"

NvM_ReplyStep NvMReply_Read(NvM_Port port, NvM_SaveReply *reply)
{
    static uint8_t bytes[NVM_REPLY_LENGTH];
    NvM_ReplyStep step;
    ssize_t size;
    size_t length;
    uint32_t flags;
    int error;
    uint8_t ok;

    step = REPLY_LOST;
    errno = 0;
    /* 待たない。長すぎる返事を切り捨てず、本当の長さを返させる */
    flags = (uint32_t)MSG_DONTWAIT | (uint32_t)MSG_TRUNC;
    size = recv(port.file, bytes, NVM_REPLY_LENGTH, (int)flags);
    error = errno;
    if ((reply != NULL) && (size > NO_BYTES))
    {
        length = (size_t)size;
        ok = NvMMessage_UnpackReply(reply, bytes, length);
    }
    else
    {
        ok = FALSE; /* 届いていない */
    }
    if (ok == TRUE)
    {
        step = REPLY_GOOD;
    }
    else if ((size < NO_BYTES) && ((error == EAGAIN) || (error == EINTR)))
    {
        step = REPLY_NONE;
    }
    else
    {
        /* 長さが違うか、相手が終わったか、口が壊れた */
    }
    explicit_bzero(bytes, NVM_REPLY_LENGTH);
    return step;
}

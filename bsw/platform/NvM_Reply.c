/* 保存のプロセスの返事を、口から読む。形が正しいかまでを見る。頼んだとおりかは、NvM.c が確かめる */
#include "NvM_Reply.h"

#include <errno.h>
#include <stddef.h>

#include <sys/socket.h>
#include <unistd.h>

#include "NvM_Message.h"
#include "NvM_Port.h"
#include "Std_Types.h"

#define RECEIVE_FLAGS (MSG_DONTWAIT | MSG_TRUNC) /* 長すぎる返事を切り捨てず、本当の長さを返させる */

NvM_ReplyStep NvMReply_Read(NvM_Port port, NvM_SaveReply *reply)
{
    static uint8_t bytes[NVM_REPLY_LENGTH];
    NvM_ReplyStep step;
    ssize_t size;
    int error;
    uint8_t hasReply;
    uint8_t isNotYet;
    uint8_t ok;

    step = REPLY_LOST;
    errno = 0;
    size = recv(port.file, bytes, NVM_REPLY_LENGTH, RECEIVE_FLAGS);
    error = errno;
    hasReply = (reply != NULL) && (size > 0);
    isNotYet = (size < 0) && ((error == EAGAIN) || (error == EINTR));
    if (hasReply == TRUE)
    {
        ok = NvMMessage_UnpackReply(reply, bytes, (size_t)size);
    }
    else
    {
        ok = FALSE; /* 届いていない */
    }
    if (ok == TRUE)
    {
        step = REPLY_GOOD;
    }
    else if (isNotYet == TRUE)
    {
        step = REPLY_NONE;
    }
    else
    {
        /* 長さが違うか、相手が終わったか、口が壊れた */
    }
    return step;
}

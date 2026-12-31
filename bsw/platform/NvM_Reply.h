/* 保存のプロセスの返事を、口から読む。NvM.c だけが使う */
#ifndef NVM_REPLY_H
#define NVM_REPLY_H

#include "NvM_Message.h"
#include "NvM_Port.h"

typedef enum
{
    REPLY_NONE = 0, /* まだ来ていない */
    REPLY_GOOD,     /* 形の正しい返事。頼んだとおりかは、これから確かめる */
    REPLY_LOST      /* 壊れているか、相手が終わった */
} NvM_ReplyStep;

/* 返事を1つ読む。来ていなくても待たない */
NvM_ReplyStep NvMReply_Read(NvM_Port port, NvM_SaveReply *reply);

#endif

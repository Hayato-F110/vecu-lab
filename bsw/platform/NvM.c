/* 不揮発メモリーの真似（PC の上のファイル）のうち、カウンターの保存を別のプロセスに頼み、返事を確かめる所。
 * 鍵は NvM_Key.c、カウンターのファイルの形と読み書きは NvM_Slot.c、保存する側は NvM_Worker.c。
 * OS の関数を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」）。 */
#include "NvM.h"

#include <errno.h>
#include <stddef.h>

#include <sys/socket.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM_Message.h"
#include "NvM_Port.h"
#include "NvM_Process.h"
#include "NvM_Slot.h"

#define NO_FILE (-1)
#define SEND_FLAGS (MSG_DONTWAIT | MSG_NOSIGNAL) /* 相手がいなくても、合図で ECU を止めない */

/* 保存のプロセス1つと、最後の頼みごと。メッセージごとに1つ持つ */
typedef struct
{
    NvM_SaveRequest request;
    uint32_t next; /* 次に書く欄。書けた欄の反対。失敗したら変えない（確かな欄を残すため） */
    NvM_Status status;
    NvM_Port port; /* 保存のプロセスとの口 */
    bool isLost;   /* 返事が壊れていたか、相手が終わった。電源を入れ直すまで使わない */
} SaveJob;

typedef enum
{
    REPLY_NONE = 0, /* まだ来ていない */
    REPLY_GOOD,     /* 形の正しい返事。頼んだとおりかは、これから確かめる */
    REPLY_LOST      /* 壊れているか、相手が終わった */
} ReplyStep;

static SaveJob Jobs[BSW_MAX_MESSAGES];
static uint32_t JobCount;
static bool WaitsInPlace; /* 頼んだ所で返事を待つ。手で時計を進める試験だけ */

static SaveJob *FindJob(uint16_t blockId);
static uint8_t CountSlots(bool both);
static ReplyStep ReadReply(int file, uint32_t flags, NvM_SaveReply *reply);
static void Lose(SaveJob *job);
static void CheckReply(SaveJob *job, NvM_SaveReply reply);
static void Look(SaveJob *job, uint32_t flags);
static void CheckQuiet(SaveJob *job);
static void Ask(SaveJob *job, uint64_t value, bool both);
static bool StartJob(SaveJob *job, uint16_t blockId);
static void EndJob(SaveJob *job);

/* 番号の頼みごとを探す。なければ NULL */
static SaveJob *FindJob(uint16_t blockId)
{
    uint32_t i;
    SaveJob *found;

    found = NULL;
    for (i = 0U; i < JobCount; i++)
    {
        if (Jobs[i].request.blockId == blockId)
        {
            found = &Jobs[i]; /* 同じ番号の頼みごとは、1つしかない */
        }
        else
        {
            /* 別の番号。次を見る */
        }
    }
    return found;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    static NvM_Slot slot;
    SaveJob *job;
    Std_ReturnType result;
    bool usable;

    job = FindJob(blockId);
    result = E_NOT_OK;
    usable = (job != NULL) && (value != NULL);
    if (usable == true)
    {
        slot.blockId = blockId;
        slot.next = 0U;
        result = NvMSlot_Read(&slot, value);
        job->next = slot.next;
    }
    else
    {
        /* 設定にない番号か、値を書く所がない */
    }
    return result;
}

/* 今回書く欄の数。both なら両方、ほかは古いほうの1つだけ */
static uint8_t CountSlots(bool both)
{
    uint8_t count;

    count = 1U;
    if (both == true)
    {
        count = NVM_SLOT_COUNT;
    }
    else
    {
        /* 古いほうの欄だけに書く */
    }
    return count;
}

/* 返事を1つ受ける。flags が MSG_DONTWAIT なら、来ていなくても待たない */
static ReplyStep ReadReply(int file, uint32_t flags, NvM_SaveReply *reply)
{
    static uint8_t bytes[NVM_REPLY_LENGTH];
    uint32_t allFlags;
    ReplyStep step;
    ssize_t size;
    int error;
    bool hasReply;
    bool isNotYet;
    bool ok;

    step = REPLY_LOST;
    allFlags = flags | (uint32_t)MSG_TRUNC; /* 長すぎる返事を切り捨てず、本当の長さを返させる */
    errno = 0;
    size = recv(file, bytes, NVM_REPLY_LENGTH, (int)allFlags);
    error = errno;
    hasReply = (reply != NULL) && (size > 0);
    isNotYet = (size < 0) && ((error == EAGAIN) || (error == EINTR));
    if (hasReply == true)
    {
        ok = NvMMessage_UnpackReply(reply, bytes, (size_t)size);
    }
    else
    {
        ok = false; /* 届いていない */
    }
    if (ok == true)
    {
        step = REPLY_GOOD;
    }
    else if (isNotYet == true)
    {
        step = REPLY_NONE;
    }
    else
    {
        /* 長さが違うか、相手が終わったか、口が壊れた */
    }
    return step;
}

static void Lose(SaveJob *job)
{
    if (job != NULL)
    {
        job->isLost = true;
        job->status = NVM_FAILED;
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
}

/* 返事が、頼んだとおりかを確かめる。違えば、何が保存されたか分からないので、そのプロセスを信じない */
static void CheckReply(SaveJob *job, NvM_SaveReply reply)
{
    bool isMine;

    isMine = false;
    if (job != NULL)
    {
        isMine = (reply.blockId == job->request.blockId) && (reply.value == job->request.value) &&
                 (reply.written <= job->request.count);
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
    if (isMine == false)
    {
        Lose(job);
    }
    else
    {
        if (reply.written == 1U)
        {
            job->next = NVM_SLOT_COUNT - 1U - job->next;
        }
        else
        {
            /* どちらにも書けなかったか、両方に書けた。次も同じ欄から書く */
        }
        if (reply.written == job->request.count)
        {
            job->status = NVM_DONE;
        }
        else
        {
            job->status = NVM_FAILED;
        }
    }
}

/* 返事を待っているときだけ、口を見る */
static void Look(SaveJob *job, uint32_t flags)
{
    static NvM_SaveReply reply;
    ReplyStep step;
    bool isWaiting;

    isWaiting = (job != NULL) && (job->status == NVM_BUSY);
    step = REPLY_NONE;
    if (isWaiting == true)
    {
        step = ReadReply(job->port.file, flags, &reply);
    }
    else
    {
        /* 結果はもう出ている */
    }
    if (step == REPLY_GOOD)
    {
        CheckReply(job, reply);
    }
    else if (step == REPLY_LOST)
    {
        Lose(job);
    }
    else
    {
        /* まだ来ていない */
    }
}

/* 頼む前に、口が空なことを確かめる。余分な返事を、これから頼む分の返事と取り違えないため */
static void CheckQuiet(SaveJob *job)
{
    static NvM_SaveReply extra;
    ReplyStep step;

    step = REPLY_LOST;
    if (job != NULL)
    {
        step = ReadReply(job->port.file, (uint32_t)MSG_DONTWAIT, &extra);
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
    if (step != REPLY_NONE)
    {
        Lose(job);
    }
    else
    {
        /* 空。頼んでよい */
    }
}

static void Ask(SaveJob *job, uint64_t value, bool both)
{
    static uint8_t bytes[NVM_REQUEST_LENGTH];
    ssize_t size;

    if (job != NULL)
    {
        job->request.value = value;
        job->request.first = (uint8_t)job->next;
        job->request.count = CountSlots(both);
        NvMMessage_PackRequest(bytes, job->request);
        size = send(job->port.file, bytes, NVM_REQUEST_LENGTH, SEND_FLAGS);
        if (size == (ssize_t)NVM_REQUEST_LENGTH)
        {
            job->status = NVM_BUSY;
        }
        else
        {
            job->status = NVM_FAILED; /* 1回で全部送る口なので、途中まで届くことはない */
        }
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    SaveJob *job;
    bool canAsk;
    bool isEnd;

    job = FindJob(blockId);
    Look(job, (uint32_t)MSG_DONTWAIT);
    canAsk = (job != NULL) && (job->status != NVM_BUSY) && (!job->isLost);
    if (canAsk == true)
    {
        CheckQuiet(job);
        canAsk = (job->isLost == false);
    }
    else
    {
        /* 頼めない。前の保存が終わっていないか、相手を信じられないか、設定にない番号 */
    }
    if (canAsk == true)
    {
        Ask(job, value, both);
        for (;;)
        {
            isEnd = (!WaitsInPlace) || (job->status != NVM_BUSY);
            if (isEnd == true)
            {
                break; /* ふだんは待たない */
            }
            else
            {
                Look(job, 0U);
            }
        }
    }
    else
    {
        /* 同上 */
    }
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    SaveJob *job;
    NvM_Status status;

    job = FindJob(blockId);
    status = NVM_FAILED;
    if (job != NULL)
    {
        Look(job, (uint32_t)MSG_DONTWAIT);
        status = job->status;
    }
    else
    {
        /* 設定にない番号 */
    }
    return status;
}

/* 保存のプロセスを1つ作り、初めの状態にする */
static bool StartJob(SaveJob *job, uint16_t blockId)
{
    bool ok;

    ok = false;
    if (job != NULL)
    {
        job->request.blockId = blockId;
        job->next = 0U;
        job->status = NVM_FAILED;
        job->isLost = false;
        ok = NvMProcess_Start(blockId, &job->port);
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
    return ok;
}

Std_ReturnType NvM_Start(bool waits)
{
    uint32_t i;
    bool ok;
    Std_ReturnType result;

    WaitsInPlace = waits;
    JobCount = 0U;
    ok = (Bsw_Ecu.messageCount <= BSW_MAX_MESSAGES);
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (ok == true)
        {
            ok = StartJob(&Jobs[i], Bsw_Messages[i].dataId);
        }
        else
        {
            /* 前のプロセスを作れなかった */
        }
        if (ok == true)
        {
            JobCount = i + 1U;
        }
        else
        {
            /* 数えない。NvM_Stop は、作った分だけを終わらせる */
        }
    }
    result = E_NOT_OK;
    if (ok == true)
    {
        result = E_OK;
    }
    else
    {
        /* 作れない。呼ぶ側が、起動をやめる */
    }
    return result;
}

/* 頼む向きだけを閉じ、最後の返事を読んでから、口を閉じる。先に全部閉じると、最後の返事を読めない */
static void EndJob(SaveJob *job)
{
    if (job != NULL)
    {
        (void)shutdown(job->port.file, SHUT_WR); /* 失敗するのは、相手がもう終わったときだけ */
        for (;;)
        {
            if (job->status != NVM_BUSY)
            {
                break;
            }
            else
            {
                Look(job, 0U);
            }
        }
        (void)close(job->port.file); /* 終わる所。続けられないので、結果は見ない */
        job->port.file = NO_FILE;    /* 2回呼ばれても、ほかの口を閉じない */
        job->isLost = true;          /* もう頼めない。最後の結果（status）は残す */
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
}

void NvM_Stop(void)
{
    uint32_t i;

    for (i = 0U; i < JobCount; i++)
    {
        EndJob(&Jobs[i]);
    }
    NvMProcess_WaitAll();
    /* JobCount は残す。最後の結果を、止まったあとにも読めるようにするため */
}

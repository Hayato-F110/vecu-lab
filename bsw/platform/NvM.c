/* 不揮発メモリーの真似（PC の上のファイル）のうち、カウンターの保存を別のプロセスに頼み、返事を確かめる所。
 * 鍵は NvM_Key.c、カウンターのファイルの形と読み書きは NvM_Slot.c、保存する側は NvM_Worker.c、
 * 返事を口から読む所は NvM_Reply.c。
 * OS の関数を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」）。 */
#include "NvM.h"

#include <stddef.h>
#include <string.h>
#include <time.h> /* cppcheck-suppress misra-c2012-21.10 ; DEV-011 */

#include <sys/socket.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM_Message.h"
#include "NvM_Port.h"
#include "NvM_Process.h"
#include "NvM_Reply.h"
#include "NvM_Slot.h"

#define NO_FILE (-1)
#define LONGEST_LOOKS (2000U) /* 返事を待つときに見る回数。1回ごとに 1 ms 休むので、約2秒 */
#define PAUSE_NS (1000000)
#define ONE_SLOT (1U)

/* 保存のプロセス1つと、最後の頼みごと。メッセージごとに1つ持つ */
typedef struct
{
    NvM_SaveRequest request;
    uint32_t next; /* 次に書く欄。書けた欄の反対。失敗したら変えない（確かな欄を残すため） */
    NvM_Status status;
    NvM_Port port;  /* 保存のプロセスとの口 */
    uint8_t isLost; /* 返事が壊れていたか、相手が終わった。電源を入れ直すまで使わない */
} SaveJob;

static SaveJob *FindJob(uint16_t blockId);
static uint8_t CountSlots(uint8_t both);
static void Lose(SaveJob *job);
static void CheckReply(SaveJob *job, NvM_SaveReply reply);
static void Look(SaveJob *job);
static void Rest(void);
static void WaitInPlace(SaveJob *job);
static void CheckQuiet(SaveJob *job);
static void Ask(SaveJob *job, uint64_t value, uint8_t both);
static uint8_t StartJob(SaveJob *job, uint16_t blockId);
static uint8_t HasFinished(void);
static void EndJob(SaveJob *job);

static const NvM_Slot NoSlot = {.next = 0U};
static const NvM_SaveReply NoReply = {.blockId = 0U};

static SaveJob Jobs[BSW_MAX_MESSAGES];
static uint32_t JobCount;
static uint8_t WaitsInPlace; /* 頼んだ所で返事を待つ。手で時計を進める試験だけ */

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

    job = FindJob(blockId);
    result = E_NOT_OK;
    if ((job != NULL) && (value != NULL))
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
    slot = NoSlot;
    return result;
}

/* 今回書く欄の数。both なら両方、ほかは古いほうの1つだけ */
static uint8_t CountSlots(uint8_t both)
{
    uint8_t count;

    count = 1U;
    if (both == TRUE)
    {
        count = NVM_SLOT_COUNT;
    }
    else
    {
        /* 古いほうの欄だけに書く */
    }
    return count;
}

static void Lose(SaveJob *job)
{
    if (job != NULL)
    {
        job->isLost = TRUE;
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
    uint8_t isMine;

    if ((job != NULL) && (reply.blockId == job->request.blockId) && (reply.value == job->request.value) &&
        (reply.written <= job->request.count))
    {
        isMine = TRUE;
    }
    else
    {
        isMine = FALSE;
    }
    if (isMine == FALSE)
    {
        Lose(job);
    }
    else
    {
        if (reply.written == ONE_SLOT)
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
static void Look(SaveJob *job)
{
    static NvM_SaveReply reply;
    NvM_ReplyStep step;

    step = REPLY_NONE;
    if ((job != NULL) && (job->status == NVM_BUSY))
    {
        step = NvMReply_Read(job->port, &reply);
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
    reply = NoReply;
}

/* 1 ms 休む。早く起きても、見る回数が決まっているので、待ちすぎない */
static void Rest(void)
{
    static const struct timespec oneMs = {.tv_sec = 0, .tv_nsec = PAUSE_NS};

    (void)nanosleep(&oneMs, NULL); /* 同上 */
}

/* 手で時計を進める試験だけ、頼んだ所で返事を待つ。来なければ、ふだんと同じ「保存中」のまま戻る */
static void WaitInPlace(SaveJob *job)
{
    uint32_t looks;

    for (looks = 0U; looks < LONGEST_LOOKS; looks++)
    {
        if ((WaitsInPlace == FALSE) || (job == NULL) || (job->status != NVM_BUSY))
        {
            break; /* ふだんは待たない */
        }
        else
        {
            Rest();
            Look(job);
        }
    }
}

/* 頼む前に、口が空なことを確かめる。余分な返事を、これから頼む分の返事と取り違えないため */
static void CheckQuiet(SaveJob *job)
{
    static NvM_SaveReply extra;
    NvM_ReplyStep step;

    step = REPLY_LOST;
    if (job != NULL)
    {
        step = NvMReply_Read(job->port, &extra);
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
    extra = NoReply;
}

static void Ask(SaveJob *job, uint64_t value, uint8_t both)
{
    static uint8_t bytes[NVM_REQUEST_LENGTH];
    uint32_t flags;
    ssize_t size;

    if (job != NULL)
    {
        job->request.value = value;
        job->request.first = (uint8_t)job->next;
        job->request.count = CountSlots(both);
        NvMMessage_PackRequest(bytes, job->request);
        /* 待たない。相手がいなくても、合図で ECU を止めない */
        flags = (uint32_t)MSG_DONTWAIT | (uint32_t)MSG_NOSIGNAL;
        size = send(job->port.file, bytes, NVM_REQUEST_LENGTH, (int)flags);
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
    explicit_bzero(bytes, NVM_REQUEST_LENGTH);
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, uint8_t both)
{
    SaveJob *job;
    uint8_t canAsk;

    job = FindJob(blockId);
    Look(job);
    canAsk = FALSE;
    if ((job != NULL) && (job->status != NVM_BUSY) && (job->isLost == FALSE))
    {
        CheckQuiet(job);
        if (job->isLost == FALSE)
        {
            canAsk = TRUE;
        }
        else
        {
            /* 余分な返事があったか、相手が終わった */
        }
    }
    else
    {
        /* 頼めない。前の保存が終わっていないか、相手を信じられないか、設定にない番号 */
    }
    if (canAsk == TRUE)
    {
        Ask(job, value, both);
        WaitInPlace(job);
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
        Look(job);
        status = job->status;
    }
    else
    {
        /* 設定にない番号 */
    }
    return status;
}

/* 保存のプロセスを1つ作り、初めの状態にする */
static uint8_t StartJob(SaveJob *job, uint16_t blockId)
{
    uint8_t ok;

    ok = FALSE;
    if (job != NULL)
    {
        job->request.blockId = blockId;
        job->next = 0U;
        job->status = NVM_FAILED;
        job->isLost = FALSE;
        ok = NvMProcess_Start(blockId, &job->port);
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
    return ok;
}

Std_ReturnType NvM_Start(uint8_t waits)
{
    uint32_t i;
    uint8_t ok;
    Std_ReturnType result;

    WaitsInPlace = waits;
    JobCount = 0U;
    if (Bsw_Ecu.messageCount <= BSW_MAX_MESSAGES)
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE; /* 置く所が足りない */
    }
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (ok == TRUE)
        {
            ok = StartJob(&Jobs[i], Bsw_Messages[i].dataId);
        }
        else
        {
            /* 前のプロセスを作れなかった */
        }
        if (ok == TRUE)
        {
            JobCount = i + 1U;
        }
        else
        {
            /* 数えない。NvM_Stop は、作った分だけを終わらせる */
        }
    }
    result = E_NOT_OK;
    if (ok == TRUE)
    {
        result = E_OK;
    }
    else
    {
        /* 作れない。呼ぶ側が、起動をやめる */
    }
    return result;
}

/* 頼んだ保存の結果が全部出て、保存のプロセスが全部終わったか。待たない */
static uint8_t HasFinished(void)
{
    uint32_t i;
    uint8_t finished;

    finished = NvMProcess_HaveEnded();
    for (i = 0U; i < JobCount; i++)
    {
        Look(&Jobs[i]);
        if (Jobs[i].status == NVM_BUSY)
        {
            finished = FALSE;
        }
        else
        {
            /* 結果が出た */
        }
    }
    return finished;
}

static void EndJob(SaveJob *job)
{
    if (job != NULL)
    {
        if (job->status == NVM_BUSY)
        {
            job->status = NVM_FAILED; /* 時間内に返事が来なかった。保存できたか分からない */
        }
        else
        {
            /* 最後の結果は、もう出ている */
        }
        (void)close(job->port.file); /* 終わる所。続けられないので、結果は見ない */
        job->port.file = NO_FILE;    /* 2回呼ばれても、ほかの口を閉じない */
        job->isLost = TRUE;          /* もう頼めない。最後の結果（status）は残す */
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
}

/* 先に、頼む向きだけを閉じる。全部閉じると、最後の返事を読めない */
Std_ReturnType NvM_Stop(void)
{
    uint32_t i;
    uint32_t looks;
    uint8_t finished;
    Std_ReturnType result;

    for (i = 0U; i < JobCount; i++)
    {
        (void)shutdown(Jobs[i].port.file, SHUT_WR); /* 失敗するのは、相手がもう終わったときだけ */
    }
    finished = HasFinished();
    for (looks = 0U; looks < LONGEST_LOOKS; looks++)
    {
        if (finished == TRUE)
        {
            break;
        }
        else
        {
            Rest();
            finished = HasFinished();
        }
    }
    for (i = 0U; i < JobCount; i++)
    {
        EndJob(&Jobs[i]);
    }
    result = E_NOT_OK;
    if (finished == TRUE)
    {
        result = E_OK;
    }
    else
    {
        /* 記憶装置が答えないなど。残ったプロセスは止めない。遅いだけなら、保存を終えて自分で終わる */
    }
    /* JobCount は残す。最後の結果を、止まったあとにも読めるようにするため */
    return result;
}

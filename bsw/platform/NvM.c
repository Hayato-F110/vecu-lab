/* 不揮発メモリーの真似（PC の上のファイル）のうち、カウンターと、裏で進む保存。鍵は NvM_Key.c、
 * カウンターのファイルの形と読み書きは NvM_Slot.c。 */
#include "NvM.h"

#include <signal.h> /* cppcheck-suppress misra-c2012-21.5 ; DEV-005 */
#include <stdatomic.h>
#include <stddef.h>

#include <pthread.h>
#include <semaphore.h>

#include "Bsw_Cfg.h"
#include "NvM_Slot.h"

/* 保存の頼みごと1つ。メッセージごとに1つ持ち、裏の処理（スレッド）も1つずつ */
typedef struct
{
    /* slot の value と both は、頼む側が status を NVM_BUSY にする前に書き、NVM_BUSY の間は裏の処理だけが読む
     */
    NvM_Slot slot;
    bool both;
    atomic_int status; /* NvM_Status。2つのスレッドが同時に触るのは、ここだけ */
    sem_t wake;
    pthread_t worker;
} SaveJob;

static SaveJob Jobs[BSW_MAX_MESSAGES];
static uint32_t JobCount;
static uint32_t WorkerCount;
static bool Background;
static atomic_bool StopRequested;

static SaveJob *FindJob(uint16_t blockId);
static uint32_t CountSlots(bool both);
static void SetStatus(SaveJob *job, bool ok);
static void Save(SaveJob *job);
static void *Work(void *parameter);
static void StartSave(SaveJob *job);
static bool StartWorker(uint32_t index);
static bool StartWorkers(void);

/* 番号の頼みごとを探す。なければ作る。足りなければ NULL */
static SaveJob *FindJob(uint16_t blockId)
{
    uint32_t i;
    SaveJob *found;
    bool canAdd;

    found = NULL;
    for (i = 0U; i < JobCount; i++)
    {
        if (Jobs[i].slot.blockId == blockId)
        {
            found = &Jobs[i]; /* 同じ番号の頼みごとは、1つしかない */
        }
        else
        {
            /* 別の番号。次を見る */
        }
    }
    canAdd = (found == NULL) && (!Background);
    if (canAdd == false)
    {
        /* 見つかった。または、裏の処理が動いていて足せない（呼ぶ側が失敗にする） */
    }
    else if (JobCount < BSW_MAX_MESSAGES)
    {
        found = &Jobs[JobCount];
        found->slot.blockId = blockId;
        found->slot.next = 0U;
        atomic_init(&found->status, NVM_FAILED);
        JobCount++;
    }
    else
    {
        /* 置き場が足りない（呼ぶ側が失敗にする） */
    }
    return found;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    SaveJob *job;
    Std_ReturnType result;
    bool usable;

    job = FindJob(blockId);
    result = E_NOT_OK;
    usable = (job != NULL) && (value != NULL);
    if (usable == true)
    {
        result = NvMSlot_Read(&job->slot, value);
    }
    else
    {
        /* 番号の置き場がないか、値を書く所がない */
    }
    return result;
}

/* 今回書く欄の数。both なら両方、ほかは古いほうの1つだけ */
static uint32_t CountSlots(bool both)
{
    uint32_t count;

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

static void SetStatus(SaveJob *job, bool ok)
{
    if (job == NULL)
    {
        /* 起きない。頼みごとは、いつもある */
    }
    else if (ok == true)
    {
        atomic_store(&job->status, NVM_DONE);
    }
    else
    {
        atomic_store(&job->status, NVM_FAILED);
    }
}

static void Save(SaveJob *job)
{
    uint32_t i;
    uint32_t count;
    bool ok;
    bool both;

    ok = (job != NULL);
    both = ok && job->both;
    count = CountSlots(both);
    for (i = 0U; i < count; i++)
    {
        if (ok == true)
        {
            ok = NvMSlot_Write(&job->slot);
        }
        else
        {
            /* 前の欄を書けなかった */
        }
        if (ok == true)
        {
            job->slot.next = NVM_SLOT_COUNT - 1U - job->slot.next;
        }
        else
        {
            /* 書けない。確かな欄を残すため、次に書く欄を変えない */
        }
    }
    SetStatus(job, ok);
}

/* 保存のスレッド。止める合図が来るまで、頼まれるたびに保存する */
static void *Work(void *parameter)
{
    SaveJob *job;
    bool stop;

    job = parameter; /* cppcheck-suppress misra-c2012-11.5 ; DEV-004 */
    stop = (parameter == NULL);
    for (;;)
    {
        NvM_Status status;
        int woke;
        bool isAsked;
        bool stopping;

        if (stop == true)
        {
            break;
        }
        else
        {
            /* 次の頼みごとを待つ */
        }
        woke = sem_wait(&job->wake);
        status = (NvM_Status)atomic_load(&job->status);
        isAsked = (woke == 0) && (status == NVM_BUSY);
        if (isAsked == true)
        {
            Save(job);
        }
        else
        {
            /* 頼みごとのない合図（止める合図など） */
        }
        /* 頼まれた保存を残して止まらない。止める合図を先に見る（逆だと、間に頼まれた分を見落とす） */
        stopping = atomic_load(&StopRequested);
        status = (NvM_Status)atomic_load(&job->status);
        stop = stopping && (status != NVM_BUSY);
    }
    return NULL;
}

/* 裏の処理が動いていれば起こし、動いていなければ、その場で保存する */
static void StartSave(SaveJob *job)
{
    int posted;

    if (job == NULL)
    {
        /* 起きない。頼みごとは、いつもある */
    }
    else if (Background == false)
    {
        Save(job);
    }
    else
    {
        posted = sem_post(&job->wake);
        if (posted != 0)
        {
            atomic_store(&job->status, NVM_FAILED);
        }
        else
        {
            /* 裏で進む */
        }
    }
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    SaveJob *job;
    NvM_Status status;

    job = FindJob(blockId);
    status = NVM_BUSY;
    if (job != NULL)
    {
        status = (NvM_Status)atomic_load(&job->status);
    }
    else
    {
        /* 番号の置き場がない */
    }
    if (status != NVM_BUSY)
    {
        job->slot.value = value;
        job->both = both;
        atomic_store(&job->status, NVM_BUSY);
        StartSave(job);
    }
    else
    {
        /* 頼めない。前の保存が終わっていないか、番号の置き場がない */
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
        status = (NvM_Status)atomic_load(&job->status);
    }
    else
    {
        /* 番号の置き場がない */
    }
    return status;
}

/* 頼みごと1つに、保存のスレッドを1つ作る */
static bool StartWorker(uint32_t index)
{
    int result;
    bool ok;

    result = sem_init(&Jobs[index].wake, 0, 0U);
    if (result == 0)
    {
        result = pthread_create(&Jobs[index].worker, NULL, &Work, &Jobs[index]);
    }
    else
    {
        /* 起こすための印を作れない */
    }
    ok = (result == 0);
    return ok;
}

/* 全部の頼みごとのスレッドを始める。1つでも始められなければ、残りを始めずに false */
static bool StartWorkers(void)
{
    uint32_t i;
    bool ok;

    ok = true;
    for (i = 0U; i < JobCount; i++)
    {
        if (ok == true)
        {
            ok = StartWorker(i);
        }
        else
        {
            /* 前のスレッドを始められなかった */
        }
        if (ok == false)
        {
            /* 数えない。NvM_Stop は、始めた分だけを止める */
        }
        else if (WorkerCount < BSW_MAX_MESSAGES)
        {
            WorkerCount++;
        }
        else
        {
            /* 起きない。頼みごとは BSW_MAX_MESSAGES まで */
        }
    }
    return ok;
}

Std_ReturnType NvM_Start(void)
{
    static sigset_t all;
    static sigset_t before;
    int filled;
    int masked;
    bool ok;
    Std_ReturnType result;

    /* 裏の処理は、合図（シグナル）を受けない。FreeRTOS の時計の合図は、OS のタスクだけが受ける */
    filled = sigfillset(&all);
    masked = pthread_sigmask(SIG_BLOCK, &all, &before);
    ok = (filled == 0) && (masked == 0);
    atomic_store(&StopRequested, false);
    if (ok == true)
    {
        ok = StartWorkers();
    }
    else
    {
        /* 合図を止められない。スレッドを始めない */
    }
    Background = ok;
    masked = pthread_sigmask(SIG_SETMASK, &before, NULL);
    ok = ok && (masked == 0);
    result = E_NOT_OK;
    if (ok == true)
    {
        result = E_OK;
    }
    else
    {
        /* 始められない。呼ぶ側が、起動をやめる */
    }
    return result;
}

void NvM_Stop(void)
{
    uint32_t i;

    atomic_store(&StopRequested, true);
    for (i = 0U; i < WorkerCount; i++)
    {
        (void)sem_post(&Jobs[i].wake);            /* 失敗は、数の上限を超えたときだけ。1回しか足さない */
        (void)pthread_join(Jobs[i].worker, NULL); /* 終わる所。続けられないので、結果は見ない */
        (void)sem_destroy(&Jobs[i].wake);         /* 同上 */
    }
    WorkerCount = 0U;
    Background = false;
}

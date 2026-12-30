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
#include "Posix.h"

#define NOT_SHARED (0) /* sem_init：ほかのプログラムと共有しない */
#define NOT_ASKED (0U) /* sem_init：まだ頼まれていない */

/* 保存の頼みごと1つ。メッセージごとに1つ持ち、裏の処理（スレッド）も1つずつ */
typedef struct
{
    /* slot の value と both は、頼む側が status を NVM_BUSY にする前に書き、NVM_BUSY の間は裏の処理だけが読む
     */
    NvM_Slot slot;
    uint8_t both;
    atomic_int status; /* NvM_Status。2つのスレッドが同時に触るのは、ここだけ */
    sem_t wake;
    pthread_t worker;
} SaveJob;

static SaveJob *AddJob(uint16_t blockId);
static SaveJob *FindJob(uint16_t blockId);
static uint32_t CountSlots(uint8_t both);
static void SetStatus(SaveJob *job, uint8_t ok);
static void Save(SaveJob *job);
static uint8_t WorkOnce(SaveJob *job);
static void *Work(void *parameter);
static void StartSave(SaveJob *job);
static uint8_t StartWorker(uint32_t index);
static uint8_t StartWorkers(void);
static uint8_t StartWithoutSignals(void);

static const sigset_t NoSignals = {0};

static SaveJob Jobs[BSW_MAX_MESSAGES];
static uint32_t JobCount;
static uint32_t WorkerCount;
static uint8_t Background;
static atomic_uchar StopRequested;

/* 番号の頼みごとを足す。足せなければ NULL（呼ぶ側が失敗にする） */
static SaveJob *AddJob(uint16_t blockId)
{
    SaveJob *added;

    added = NULL;
    if ((Background == FALSE) && (JobCount < BSW_MAX_MESSAGES))
    {
        added = &Jobs[JobCount];
        added->slot.blockId = blockId;
        added->slot.next = 0U;
        atomic_init(&added->status, NVM_FAILED);
        JobCount++;
    }
    else
    {
        /* 裏の処理が動いていて足せないか、置き場が足りない */
    }
    return added;
}

/* 番号の頼みごとを探す。なければ作る。足りなければ NULL */
static SaveJob *FindJob(uint16_t blockId)
{
    uint32_t i;
    SaveJob *found;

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
    if (found == NULL)
    {
        found = AddJob(blockId);
    }
    else
    {
        /* 見つかった */
    }
    return found;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    SaveJob *job;
    Std_ReturnType result;

    job = FindJob(blockId);
    result = E_NOT_OK;
    if ((job != NULL) && (value != NULL))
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
static uint32_t CountSlots(uint8_t both)
{
    uint32_t count;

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

static void SetStatus(SaveJob *job, uint8_t ok)
{
    if (job == NULL)
    {
        /* 起きない。頼みごとは、いつもある */
    }
    else if (ok == TRUE)
    {
        atomic_store(&job->status, NVM_DONE);
    }
    else
    {
        atomic_store(&job->status, NVM_FAILED);
    }
}

/* 頼まれた値を、欄に書く。書けなければ、そこでやめる */
static void Save(SaveJob *job)
{
    uint32_t i;
    uint32_t count;
    uint8_t ok;

    if (job != NULL)
    {
        ok = TRUE;
        count = CountSlots(job->both);
        for (i = 0U; i < count; i++)
        {
            if (ok == TRUE)
            {
                ok = NvMSlot_Write(&job->slot);
            }
            else
            {
                /* 前の欄を書けなかった */
            }
            if (ok == TRUE)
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
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
}

/* 頼みごとを1回待って保存する。止まってよければ TRUE */
static uint8_t WorkOnce(SaveJob *job)
{
    NvM_Status status;
    int woke;
    uint8_t stopping;
    uint8_t stop;

    stop = TRUE;
    if (job != NULL)
    {
        woke = sem_wait(&job->wake);
        status = (NvM_Status)atomic_load(&job->status);
        if ((woke == POSIX_OK) && (status == NVM_BUSY))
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
        if ((stopping == FALSE) || (status == NVM_BUSY))
        {
            stop = FALSE;
        }
        else
        {
            /* 残っている頼みごとはない */
        }
    }
    else
    {
        /* 起きない。StartWorker は、いつも頼みごとを渡す */
    }
    return stop;
}

/* 保存のスレッド。止める合図が来るまで、頼まれるたびに保存する */
static void *Work(void *parameter)
{
    SaveJob *job;
    uint8_t stop;

    job = parameter; /* cppcheck-suppress misra-c2012-11.5 ; DEV-004 */
    if (parameter != NULL)
    {
        stop = FALSE;
    }
    else
    {
        stop = TRUE;
    }
    for (;;)
    {
        if (stop == TRUE)
        {
            break;
        }
        else
        {
            stop = WorkOnce(job);
        }
    }
    return parameter; /* だれも見ない */
}

/* 裏の処理が動いていれば起こし、動いていなければ、その場で保存する */
static void StartSave(SaveJob *job)
{
    int posted;

    if (job == NULL)
    {
        /* 起きない。頼みごとは、いつもある */
    }
    else if (Background == FALSE)
    {
        Save(job);
    }
    else
    {
        posted = sem_post(&job->wake);
        if (posted != POSIX_OK)
        {
            atomic_store(&job->status, NVM_FAILED);
        }
        else
        {
            /* 裏で進む */
        }
    }
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, uint8_t both)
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
static uint8_t StartWorker(uint32_t index)
{
    int result;
    uint8_t ok;

    result = sem_init(&Jobs[index].wake, NOT_SHARED, NOT_ASKED);
    if (result == POSIX_OK)
    {
        result = pthread_create(&Jobs[index].worker, NULL, &Work, &Jobs[index]);
    }
    else
    {
        /* 起こすための印を作れない */
    }
    if (result == POSIX_OK)
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    return ok;
}

/* 全部の頼みごとのスレッドを始める。1つでも始められなければ、残りを始めずに false */
static uint8_t StartWorkers(void)
{
    uint32_t i;
    uint8_t ok;

    ok = TRUE;
    for (i = 0U; i < JobCount; i++)
    {
        if (ok == TRUE)
        {
            ok = StartWorker(i);
        }
        else
        {
            /* 前のスレッドを始められなかった */
        }
        if (ok == FALSE)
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

/* 裏の処理は、合図（シグナル）を受けない。FreeRTOS の時計の合図は、OS のタスクだけが受ける */
static uint8_t StartWithoutSignals(void)
{
    static sigset_t all;
    static sigset_t before;
    int filled;
    int masked;
    uint8_t ok;

    ok = FALSE;
    filled = sigfillset(&all);
    masked = pthread_sigmask(SIG_BLOCK, &all, &before);
    if ((filled == POSIX_OK) && (masked == POSIX_OK))
    {
        ok = StartWorkers();
    }
    else
    {
        /* 合図を止められない。スレッドを始めない */
    }
    Background = ok;
    masked = pthread_sigmask(SIG_SETMASK, &before, NULL);
    if (masked != POSIX_OK)
    {
        ok = FALSE;
    }
    else
    {
        /* 合図の受け方を、元に戻した */
    }
    all = NoSignals;
    before = NoSignals;
    return ok;
}

Std_ReturnType NvM_Start(void)
{
    uint8_t stop;
    uint8_t ok;
    Std_ReturnType result;

    stop = FALSE;
    atomic_store(&StopRequested, stop);
    ok = StartWithoutSignals();
    if (ok == TRUE)
    {
        result = E_OK;
    }
    else
    {
        /* 始められない。呼ぶ側が、起動をやめる */
        result = E_NOT_OK;
    }
    return result;
}

void NvM_Stop(void)
{
    uint32_t i;
    uint8_t stop;

    stop = TRUE;
    atomic_store(&StopRequested, stop);
    for (i = 0U; i < WorkerCount; i++)
    {
        (void)sem_post(&Jobs[i].wake);            /* 失敗は、数の上限を超えたときだけ。1回しか足さない */
        (void)pthread_join(Jobs[i].worker, NULL); /* 終わる所。続けられないので、結果は見ない */
        (void)sem_destroy(&Jobs[i].wake);         /* 同上 */
    }
    WorkerCount = 0U;
    Background = FALSE;
}

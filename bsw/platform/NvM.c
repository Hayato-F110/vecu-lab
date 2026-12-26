/* 不揮発メモリーの真似（PC の上のファイル）。ファイルの読み書きは NvM_File.c、
 * 置き場所を示す環境変数の名前は NvM_Folder.h。
 * 標準入出力を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」）。 */
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <string.h>
#include <unistd.h>

#include "Bsw.h"
#include "NvM_File.h"
#include "NvM_Folder.h"

/* 値と、その反転を続けて書く（壊れたことに気づくため） */
#define INVERTED_AT (sizeof(uint64_t))
#define RECORD_LENGTH (2U * sizeof(uint64_t))
/* カウンターのファイルは、同じ形の欄が2つ。古いほうへ上書きするので、途中で止まっても片方は残る。
 * 記憶装置が1度に書く大きさ（4096 バイト）より離し、片方を書く間に、もう片方が壊れないようにする */
#define SLOT_COUNT (2U)
#define SLOT_DISTANCE (4096U)
#define COUNTER_FILE_LENGTH (SLOT_DISTANCE + RECORD_LENGTH)
#define KEY_RECORD_LENGTH (CSM_KEY_LENGTH * 2U) /* 鍵 16 バイトと、その反転 16 バイト */

/* 保存の頼みごと1つ。メッセージごとに1つ持ち、裏の処理（スレッド）も1つずつ */
typedef struct
{
    uint16_t blockId;
    uint32_t next; /* 次に書く欄。書けた欄の反対。失敗したら変えない（確かな欄を残すため） */
    /* value と both は、頼む側が status を NVM_BUSY にする前に書き、NVM_BUSY の間は裏の処理だけが読む */
    uint64_t value;
    bool both;
    atomic_int status; /* NvM_Status。2つのスレッドが同時に触るのは、ここだけ */
    sem_t wake;
    pthread_t worker;
    /* 保存の作業用。裏の処理は同時に動くので、頼みごとごとに持つ */
    char path[NVM_PATH_LENGTH];
    uint8_t record[RECORD_LENGTH];
} Job;

static Job Jobs[BSW_MAX_MESSAGES];
static uint32_t JobCount;
static uint32_t WorkerCount;
static bool Background;
static atomic_bool Stopping;

static NvM_FileName CounterFile(uint16_t blockId);
static NvM_FileName KeyFile(uint8_t keyId);
static Job *FindJob(uint16_t blockId);
static void MakeRecord(uint8_t *record, uint64_t value);
static bool ReadRecord(const uint8_t *record, uint64_t *value);
static Std_ReturnType PickNewest(const uint8_t *content, Job *job, uint64_t *value);
static bool WriteSlot(Job *job);
static void Save(Job *job);
static void *Work(void *parameter);

/* 読む側と書く側で、名前の部品を1か所にそろえる。違うと「ファイルなし＝工場出荷」と読み違え、再送を断れない
 */
static NvM_FileName CounterFile(uint16_t blockId)
{
    NvM_FileName name;

    name.variable = NVM_FOLDER;
    name.kind = "counter";
    name.id = blockId;
    return name;
}

static NvM_FileName KeyFile(uint8_t keyId)
{
    NvM_FileName name;

    name.variable = NVM_KEY_FOLDER;
    name.kind = "key";
    name.id = keyId;
    return name;
}

/* 番号の頼みごとを探す。なければ作る。足りなければ NULL */
static Job *FindJob(uint16_t blockId)
{
    uint32_t i;
    Job *found;

    found = NULL;
    for (i = 0U; (i < JobCount) && (found == NULL); i++)
    {
        if (Jobs[i].blockId == blockId)
        {
            found = &Jobs[i];
        }
        else
        {
            /* 別の番号。次を見る */
        }
    }
    if ((found == NULL) && (!Background) && (JobCount < BSW_MAX_MESSAGES))
    {
        found = &Jobs[JobCount];
        found->blockId = blockId;
        found->next = 0U;
        atomic_init(&found->status, NVM_FAILED);
        JobCount++;
    }
    else
    {
        /* 見つかった。または、裏の処理が動いていて足せない（呼ぶ側が失敗にする） */
    }
    return found;
}

static void MakeRecord(uint8_t *record, uint64_t value)
{
    uint32_t i;
    uint64_t rest;

    rest = value;
    for (i = 0U; (i < INVERTED_AT) && (record != NULL); i++)
    {
        record[i] = (uint8_t)(rest & BYTE_MASK); /* 小さい桁から並べる */
        record[INVERTED_AT + i] = (uint8_t)(record[i] ^ BYTE_MASK);
        rest >>= BITS_PER_BYTE;
    }
}

static bool ReadRecord(const uint8_t *record, uint64_t *value)
{
    uint32_t i;
    uint8_t wrong;

    wrong = 0U;
    if ((record != NULL) && (value != NULL))
    {
        *value = 0U;
        for (i = 0U; i < INVERTED_AT; i++)
        {
            *value |= (uint64_t)record[i] << (BITS_PER_BYTE * i);
            wrong |= (uint8_t)(record[i] ^ record[INVERTED_AT + i] ^ BYTE_MASK);
        }
    }
    else
    {
        wrong = BYTE_MASK; /* 読むものがない */
    }
    return wrong == 0U;
}

/* 壊れていない欄のうち、大きいほうを選び、次はもう片方に書かせる。両方が壊れていれば E_NOT_OK */
static Std_ReturnType PickNewest(const uint8_t *content, Job *job, uint64_t *value)
{
    uint32_t i;
    bool found;

    found = false;
    for (i = 0U; (i < SLOT_COUNT) && (content != NULL) && (job != NULL) && (value != NULL); i++)
    {
        static uint64_t stored;

        if (ReadRecord(&content[i * SLOT_DISTANCE], &stored) && ((!found) || (stored > *value)))
        {
            *value = stored;
            job->next = SLOT_COUNT - 1U - i;
            found = true;
        }
        else
        {
            /* 壊れているか、もう片方より古い */
        }
    }
    return found ? E_OK : E_NOT_OK;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    NvM_FileName name;
    static char path[NVM_PATH_LENGTH];
    static uint8_t content[COUNTER_FILE_LENGTH];
    Job *job;
    Std_ReturnType result;

    name = CounterFile(blockId);
    job = FindJob(blockId);
    result = E_NOT_OK;
    if ((job != NULL) && (value != NULL) && NvMFile_MakePath(path, name, NVM_STORED))
    {
        result = NvMFile_ReadExact(path, content, sizeof(content));
        if (result == E_OK)
        {
            result = PickNewest(content, job, value);
        }
        else if ((result == E_NO_DATA) && (!NvMFile_CheckFolder(NVM_FOLDER, false)))
        {
            /* フォルダごとないのは、工場出荷の状態ではなく、置き場所の間違い */
            result = E_NOT_OK;
        }
        else
        {
            /* ファイルだけがない（工場出荷の状態）か、読めない */
        }
    }
    else
    {
        /* 番号の置き場がないか、名前を作れない */
    }
    return result;
}

/* 両方の欄が同じ値の、新しいファイルに置き換える */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    uint32_t i;
    NvM_FileName name;
    static uint8_t content[COUNTER_FILE_LENGTH];

    name = CounterFile(blockId);
    for (i = 0U; i < SLOT_COUNT; i++)
    {
        MakeRecord(&content[i * SLOT_DISTANCE], value);
    }
    return NvMFile_Replace(name, content, sizeof(content));
}

/* 1つの欄に上書きし、記憶装置まで書き込む */
static bool WriteSlot(Job *job)
{
    bool ok;

    ok = false;
    if ((job != NULL) && NvMFile_MakePath(job->path, CounterFile(job->blockId), NVM_STORED))
    {
        int file;

        MakeRecord(job->record, job->value);
        file = open(job->path, O_WRONLY | O_CLOEXEC);
        if (file >= 0)
        {
            ok = (pwrite(file, job->record, sizeof(job->record), (off_t)job->next * (off_t)SLOT_DISTANCE) ==
                  (ssize_t)sizeof(job->record)) &&
                 (fsync(file) == 0);
            ok = (close(file) == 0) && ok;
        }
        else
        {
            /* ファイルを開けない。書かずに失敗にする */
        }
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    return ok;
}

static void Save(Job *job)
{
    uint32_t i;
    uint32_t times;
    bool ok;

    times = ((job != NULL) && job->both) ? SLOT_COUNT : 1U;
    ok = true;
    for (i = 0U; (i < times) && ok; i++)
    {
        ok = WriteSlot(job);
        if (ok)
        {
            job->next = SLOT_COUNT - 1U - job->next;
        }
        else
        {
            /* 書けない。確かな欄を残すため、次に書く欄を変えない */
        }
    }
    if (job != NULL)
    {
        atomic_store(&job->status, ok ? NVM_DONE : NVM_FAILED);
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
}

/* 保存のスレッド。止める合図が来るまで、頼まれるたびに保存する */
static void *Work(void *parameter)
{
    Job *job;

    job = parameter;
    for (;;)
    {
        if ((parameter != NULL) && (sem_wait(&job->wake) == 0) && (atomic_load(&job->status) == NVM_BUSY))
        {
            Save(job);
        }
        else
        {
            /* 頼みごとのない合図（止める合図など） */
        }
        /* 頼まれた保存を残して止まらない。止める合図を先に見る（逆だと、間に頼まれた分を見落とす） */
        if ((parameter == NULL) || (atomic_load(&Stopping) && (atomic_load(&job->status) != NVM_BUSY)))
        {
            break;
        }
        else
        {
            /* 次の頼みごとを待つ */
        }
    }
    return NULL;
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    Job *job;

    job = FindJob(blockId);
    if ((job != NULL) && (atomic_load(&job->status) != NVM_BUSY))
    {
        job->value = value;
        job->both = both;
        atomic_store(&job->status, NVM_BUSY);
        if (!Background)
        {
            Save(job);
        }
        else if (sem_post(&job->wake) != 0)
        {
            atomic_store(&job->status, NVM_FAILED);
        }
        else
        {
            /* 裏で進む */
        }
    }
    else
    {
        /* 頼めない。前の保存が終わっていないか、番号の置き場がない */
    }
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    Job *job;

    job = FindJob(blockId);
    return (job == NULL) ? NVM_FAILED : (NvM_Status)atomic_load(&job->status);
}

Std_ReturnType NvM_Start(void)
{
    uint32_t i;
    static sigset_t all;
    static sigset_t before;
    bool ok;

    ok = (sigfillset(&all) == 0) && (pthread_sigmask(SIG_BLOCK, &all, &before) == 0);
    /* 裏の処理は、合図（シグナル）を受けない。FreeRTOS の時計の合図は、OS のタスクだけが受ける */
    atomic_store(&Stopping, false);
    for (i = 0U; (i < JobCount) && (WorkerCount < BSW_MAX_MESSAGES) && ok; i++)
    {
        ok = (sem_init(&Jobs[i].wake, 0, 0U) == 0) &&
             (pthread_create(&Jobs[i].worker, NULL, Work, &Jobs[i]) == 0);
        if (ok)
        {
            WorkerCount++;
        }
        else
        {
            /* 始められない。くり返しを抜けて、失敗を返す */
        }
    }
    Background = ok;
    return ((pthread_sigmask(SIG_SETMASK, &before, NULL) == 0) && ok) ? E_OK : E_NOT_OK;
}

void NvM_Stop(void)
{
    uint32_t i;

    atomic_store(&Stopping, true);
    for (i = 0U; i < WorkerCount; i++)
    {
        (void)sem_post(&Jobs[i].wake);            /* 失敗は、数の上限を超えたときだけ。1回しか足さない */
        (void)pthread_join(Jobs[i].worker, NULL); /* 終わる所。続けられないので、結果は見ない */
        (void)sem_destroy(&Jobs[i].wake);         /* 同上 */
    }
    WorkerCount = 0U;
    Background = false;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    size_t i;
    NvM_FileName name;
    static char path[NVM_PATH_LENGTH];
    static uint8_t record[KEY_RECORD_LENGTH]; /* 鍵が入る。使い終わったら、すぐ消す */
    Std_ReturnType result;

    name = KeyFile(keyId);
    result = E_NOT_OK;
    if ((key != NULL) && NvMFile_MakePath(path, name, NVM_STORED) &&
        (NvMFile_ReadExact(path, record, sizeof(record)) == E_OK))
    {
        uint8_t wrong;

        wrong = 0U;
        for (i = 0U; i < CSM_KEY_LENGTH; i++)
        {
            wrong |= (uint8_t)(record[i] ^ record[CSM_KEY_LENGTH + i] ^ BYTE_MASK);
        }
        if (wrong == 0U)
        {
            (void)memcpy(key, record, CSM_KEY_LENGTH);
            result = E_OK;
        }
        else
        {
            /* 壊れている。key には書かない */
        }
    }
    else
    {
        /* ファイルがないか、長さが違う */
    }
    explicit_bzero(record, sizeof(record));
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    size_t i;
    NvM_FileName name;
    static uint8_t record[KEY_RECORD_LENGTH]; /* 同上 */
    Std_ReturnType result;

    name = KeyFile(keyId);
    for (i = 0U; (i < CSM_KEY_LENGTH) && (key != NULL); i++)
    {
        record[i] = key[i];
        record[CSM_KEY_LENGTH + i] = (uint8_t)(key[i] ^ BYTE_MASK);
    }
    result = (key == NULL) ? E_NOT_OK : NvMFile_Replace(name, record, sizeof(record));
    explicit_bzero(record, sizeof(record));
    return result;
}

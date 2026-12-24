/* 不揮発メモリーの真似（PC の上のファイル）。置き場所は環境変数 VECU_NVM_DIR・VECU_KEY_DIR。
 * 標準入出力を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」）。 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "Bsw.h"

#define PATH_LENGTH (512U)
#define NVM_FOLDER "VECU_NVM_DIR"
#define KEY_FOLDER "VECU_KEY_DIR"
#define RECORD_LENGTH (16U) /* 値 8 バイトと、その反転 8 バイト（壊れたことに気づくため） */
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
    uint64_t value;
    bool both;
    atomic_int status; /* NvM_Status。ここだけを、2つのスレッドで見る */
    sem_t wake;
    pthread_t worker;
} Job;

static Job Jobs[BSW_MAX_MESSAGES];
static uint32_t JobCount = 0U;
static uint32_t WorkerCount = 0U;
static bool Background = false;
static atomic_bool Stopping = false;

/* 名前に ECU の名前を入れる。2つの ECU が同じ置き場所を使っても、互いの値を上書きしない */
static bool MakePath(char *path, const char *variable, const char *kind, unsigned int id, const char *suffix)
{
    const char *const directory = getenv(variable);
    int written = -1;

    if (directory != NULL)
    {
        written = snprintf(path, PATH_LENGTH, "%s/%s_%s_%u%s", directory, kind, Bsw_EcuName, id, suffix);
    }
    return (written > 0) && ((size_t)written < PATH_LENGTH);
}

/* 置き場所のフォルダを開く。sync なら、名前の変更を記憶装置まで書き込む */
static bool CheckFolder(const char *variable, bool sync)
{
    const char *const directory = getenv(variable);
    bool ok = false;

    if (directory != NULL)
    {
        const int folder = open(directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC);

        if (folder >= 0)
        {
            ok = (!sync) || (fsync(folder) == 0);
            (void)close(folder);
        }
    }
    return ok;
}

/* ちょうど length バイトのファイルだけを受け入れる */
static Std_ReturnType ReadExact(const char *path, uint8_t *data, size_t length)
{
    Std_ReturnType result = E_NOT_OK;
    const int file = open(path, O_RDONLY | O_CLOEXEC);

    if (file < 0)
    {
        result = (errno == ENOENT) ? E_NO_DATA : E_NOT_OK;
    }
    else
    {
        uint8_t extra;

        if ((read(file, data, length) == (ssize_t)length) && (read(file, &extra, 1U) == 0))
        {
            result = E_OK;
        }
        (void)close(file);
    }
    return result;
}

/* 書き終えてから名前を替える。途中で止まっても、前の値か新しい値のどちらかが残る */
static Std_ReturnType Replace(const char *variable, const char *kind, unsigned int id, const uint8_t *record,
                              size_t length)
{
    char path[PATH_LENGTH];
    char temporary[PATH_LENGTH];
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, variable, kind, id, ".bin") && MakePath(temporary, variable, kind, id, ".new"))
    {
        const int file = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);

        if (file >= 0)
        {
            bool ok = (write(file, record, length) == (ssize_t)length) && (fsync(file) == 0);

            ok = (close(file) == 0) && ok;
            /* フォルダも書き込むまでは、停電で名前の変更が消えることがある */
            if (ok && (rename(temporary, path) == 0) && CheckFolder(variable, true))
            {
                result = E_OK;
            }
        }
    }
    return result;
}

/* 番号の頼みごとを探す。なければ作る。足りなければ NULL */
static Job *FindJob(uint16_t blockId)
{
    Job *found = NULL;

    for (uint32_t i = 0U; (i < JobCount) && (found == NULL); i++)
    {
        if (Jobs[i].blockId == blockId)
        {
            found = &Jobs[i];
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
    return found;
}

static void MakeRecord(uint8_t *record, uint64_t value)
{
    const uint64_t inverted = ~value;

    (void)memcpy(&record[0], &value, sizeof(value));
    (void)memcpy(&record[8], &inverted, sizeof(inverted));
}

static bool ReadRecord(const uint8_t *record, uint64_t *value)
{
    uint64_t inverted;

    (void)memcpy(value, &record[0], sizeof(*value));
    (void)memcpy(&inverted, &record[8], sizeof(inverted));
    return *value == ~inverted;
}

/* 壊れていない欄のうち、大きいほう。両方が壊れていれば E_NOT_OK */
Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    char path[PATH_LENGTH];
    static uint8_t content[COUNTER_FILE_LENGTH];
    Job *const job = FindJob(blockId);
    Std_ReturnType result = E_NOT_OK;

    if ((job != NULL) && MakePath(path, NVM_FOLDER, "counter", blockId, ".bin"))
    {
        result = ReadExact(path, content, sizeof(content));
        if (result == E_OK)
        {
            bool found = false;

            for (uint32_t i = 0U; i < SLOT_COUNT; i++)
            {
                uint64_t stored;

                if (ReadRecord(&content[i * SLOT_DISTANCE], &stored) && ((!found) || (stored > *value)))
                {
                    *value = stored;
                    job->next = SLOT_COUNT - 1U - i;
                    found = true;
                }
            }
            result = found ? E_OK : E_NOT_OK;
        }
        else if ((result == E_NO_DATA) && (!CheckFolder(NVM_FOLDER, false)))
        {
            /* フォルダごとないのは、工場出荷の状態ではなく、置き場所の間違い */
            result = E_NOT_OK;
        }
        else
        {
            /* ファイルだけがない（工場出荷の状態）か、読めない */
        }
    }
    return result;
}

/* 両方の欄が同じ値の、新しいファイルに置き換える */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    static uint8_t content[COUNTER_FILE_LENGTH];

    for (uint32_t i = 0U; i < SLOT_COUNT; i++)
    {
        MakeRecord(&content[i * SLOT_DISTANCE], value);
    }
    return Replace(NVM_FOLDER, "counter", blockId, content, sizeof(content));
}

/* 1つの欄に上書きし、記憶装置まで書き込む */
static bool WriteSlot(uint16_t blockId, uint32_t slot, uint64_t value)
{
    char path[PATH_LENGTH];
    uint8_t record[RECORD_LENGTH];
    bool ok = false;

    MakeRecord(record, value);
    if (MakePath(path, NVM_FOLDER, "counter", blockId, ".bin"))
    {
        const int file = open(path, O_WRONLY | O_CLOEXEC);

        if (file >= 0)
        {
            ok = (pwrite(file, record, sizeof(record), (off_t)slot * (off_t)SLOT_DISTANCE) ==
                  (ssize_t)sizeof(record)) &&
                 (fsync(file) == 0);
            ok = (close(file) == 0) && ok;
        }
    }
    return ok;
}

static void Save(Job *job)
{
    const uint32_t times = job->both ? SLOT_COUNT : 1U;
    bool ok = true;

    for (uint32_t i = 0U; (i < times) && ok; i++)
    {
        ok = WriteSlot(job->blockId, job->next, job->value);
        if (ok)
        {
            job->next = SLOT_COUNT - 1U - job->next;
        }
    }
    atomic_store(&job->status, ok ? NVM_DONE : NVM_FAILED);
}

static void *Work(void *parameter)
{
    Job *const job = parameter;
    bool running = true;

    while (running)
    {
        if ((sem_wait(&job->wake) == 0) && (atomic_load(&job->status) == NVM_BUSY))
        {
            Save(job);
        }
        /* 頼まれた保存を残して止まらない。止める合図を先に見る（逆だと、間に頼まれた分を見落とす） */
        running = (!atomic_load(&Stopping)) || (atomic_load(&job->status) == NVM_BUSY);
    }
    return NULL;
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    Job *const job = FindJob(blockId);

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
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    Job *const job = FindJob(blockId);

    return (job == NULL) ? NVM_FAILED : (NvM_Status)atomic_load(&job->status);
}

Std_ReturnType NvM_Start(void)
{
    sigset_t all;
    sigset_t before;
    bool ok = (sigfillset(&all) == 0) && (pthread_sigmask(SIG_BLOCK, &all, &before) == 0);

    /* 裏の処理は、合図（シグナル）を受けない。FreeRTOS の時計の合図は、OS のタスクだけが受ける */
    atomic_store(&Stopping, false);
    for (uint32_t i = 0U; (i < JobCount) && ok; i++)
    {
        ok = (sem_init(&Jobs[i].wake, 0, 0U) == 0) &&
             (pthread_create(&Jobs[i].worker, NULL, Work, &Jobs[i]) == 0);
        WorkerCount += ok ? 1U : 0U;
    }
    Background = ok;
    return ((pthread_sigmask(SIG_SETMASK, &before, NULL) == 0) && ok) ? E_OK : E_NOT_OK;
}

void NvM_Stop(void)
{
    atomic_store(&Stopping, true);
    for (uint32_t i = 0U; i < WorkerCount; i++)
    {
        (void)sem_post(&Jobs[i].wake);
        (void)pthread_join(Jobs[i].worker, NULL);
        (void)sem_destroy(&Jobs[i].wake);
    }
    WorkerCount = 0U;
    Background = false;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    char path[PATH_LENGTH];
    uint8_t record[KEY_RECORD_LENGTH] = {0};
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, KEY_FOLDER, "key", keyId, ".bin") && (ReadExact(path, record, sizeof(record)) == E_OK))
    {
        uint8_t wrong = 0U;

        for (size_t i = 0U; i < CSM_KEY_LENGTH; i++)
        {
            wrong |= (uint8_t)(record[i] ^ record[CSM_KEY_LENGTH + i] ^ 0xFFU);
        }
        if (wrong == 0U)
        {
            (void)memcpy(key, record, CSM_KEY_LENGTH);
            result = E_OK;
        }
    }
    explicit_bzero(record, sizeof(record));
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    uint8_t record[KEY_RECORD_LENGTH];
    Std_ReturnType result;

    for (size_t i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        record[i] = key[i];
        record[CSM_KEY_LENGTH + i] = (uint8_t)(key[i] ^ 0xFFU);
    }
    result = Replace(KEY_FOLDER, "key", keyId, record, sizeof(record));
    explicit_bzero(record, sizeof(record));
    return result;
}

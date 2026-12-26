/* 不揮発メモリーの真似（PC の上のファイル）。置き場所を示す環境変数の名前は NvM_Folder.h。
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
#include "NvM_Folder.h"

#define PATH_LENGTH (512U)
/* 値と、その反転を続けて書く（壊れたことに気づくため） */
#define INVERTED_AT (sizeof(uint64_t))
#define RECORD_LENGTH (2U * sizeof(uint64_t))
#define OWNER_ONLY (0600) /* ファイルの権限：持ち主だけが読み書きできる */
/* カウンターのファイルは、同じ形の欄が2つ。古いほうへ上書きするので、途中で止まっても片方は残る。
 * 記憶装置が1度に書く大きさ（4096 バイト）より離し、片方を書く間に、もう片方が壊れないようにする */
#define SLOT_COUNT (2U)
#define SLOT_DISTANCE (4096U)
#define COUNTER_FILE_LENGTH (SLOT_DISTANCE + RECORD_LENGTH)
#define KEY_RECORD_LENGTH (CSM_KEY_LENGTH * 2U) /* 鍵 16 バイトと、その反転 16 バイト */
#define STORED ".bin"                           /* 保存した値のファイルの、名前の終わり */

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
} Job;

/* ファイルの名前の部品 */
typedef struct
{
    const char *variable; /* 置き場所を示す環境変数の名前 */
    const char *kind;
    unsigned int id;
} FileName;

static Job Jobs[BSW_MAX_MESSAGES];
static uint32_t JobCount = 0U;
static uint32_t WorkerCount = 0U;
static bool Background = false;
static atomic_bool Stopping = false;

static FileName CounterFile(uint16_t blockId);
static FileName KeyFile(uint8_t keyId);
static bool MakePath(char *path, const FileName *name, const char *suffix);
static bool CheckFolder(const char *variable, bool sync);
static Std_ReturnType ReadExact(const char *path, uint8_t *data, size_t length);
static Std_ReturnType Replace(const FileName *name, const uint8_t *record, size_t length);
static Job *FindJob(uint16_t blockId);
static void MakeRecord(uint8_t *record, uint64_t value);
static bool ReadRecord(const uint8_t *record, uint64_t *value);
static Std_ReturnType PickNewest(const uint8_t *content, Job *job, uint64_t *value);
static bool WriteSlot(uint16_t blockId, uint32_t slot, uint64_t value);
static void Save(Job *job);
static void *Work(void *parameter);

/* 読む側と書く側で、名前の部品を1か所にそろえる。違うと「ファイルなし＝工場出荷」と読み違え、再送を断れない
 */
static FileName CounterFile(uint16_t blockId)
{
    const FileName name = {.variable = NVM_FOLDER, .kind = "counter", .id = blockId};

    return name;
}

static FileName KeyFile(uint8_t keyId)
{
    const FileName name = {.variable = NVM_KEY_FOLDER, .kind = "key", .id = keyId};

    return name;
}

/* 名前に ECU の名前を入れる。2つの ECU が同じ置き場所を使っても、互いの値を上書きしない */
static bool MakePath(char *path, const FileName *name, const char *suffix)
{
    const char *const directory = getenv(name->variable);
    int written = -1;

    if (directory != NULL)
    {
        written = snprintf(path, PATH_LENGTH, "%s/%s_%s_%u%s", directory, name->kind, Bsw_Ecu.name, name->id,
                           suffix);
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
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
            (void)close(folder); /* 読むために開いただけ。失敗しても、書いた値は変わらない */
        }
        else
        {
            /* フォルダを開けない */
        }
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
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
        else
        {
            /* 長さが違う。途中までの値を使わない */
        }
        (void)close(file); /* 読むために開いただけ。失敗しても、読めた値は正しい */
    }
    return result;
}

/* 書き終えてから名前を替える。途中で止まっても、前の値か新しい値のどちらかが残る */
static Std_ReturnType Replace(const FileName *name, const uint8_t *record, size_t length)
{
    char path[PATH_LENGTH];
    char temporary[PATH_LENGTH];
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, name, STORED) && MakePath(temporary, name, ".new"))
    {
        const int file = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, OWNER_ONLY);

        if (file >= 0)
        {
            bool ok = (write(file, record, length) == (ssize_t)length) && (fsync(file) == 0);

            ok = (close(file) == 0) && ok;
            /* フォルダも書き込むまでは、停電で名前の変更が消えることがある */
            if (ok && (rename(temporary, path) == 0) && CheckFolder(name->variable, true))
            {
                result = E_OK;
            }
            else
            {
                /* 名前を替える前の失敗なら、前のファイルが残っている。フォルダを書き込めなかっただけなら、
                 * もう新しいファイルに替わっていて、次の起動では新しい値になりうる */
            }
        }
        else
        {
            /* 仮のファイルを作れない。前のファイルは変えていない */
        }
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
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
    const uint64_t inverted = ~value;

    (void)memcpy(&record[0], &value, sizeof(value));
    (void)memcpy(&record[INVERTED_AT], &inverted, sizeof(inverted));
}

static bool ReadRecord(const uint8_t *record, uint64_t *value)
{
    uint64_t inverted;

    (void)memcpy(value, &record[0], sizeof(*value));
    (void)memcpy(&inverted, &record[INVERTED_AT], sizeof(inverted));
    return *value == ~inverted;
}

/* 壊れていない欄のうち、大きいほうを選び、次はもう片方に書かせる。両方が壊れていれば E_NOT_OK */
static Std_ReturnType PickNewest(const uint8_t *content, Job *job, uint64_t *value)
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
        else
        {
            /* 壊れているか、もう片方より古い */
        }
    }
    return found ? E_OK : E_NOT_OK;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    const FileName name = CounterFile(blockId);
    char path[PATH_LENGTH];
    static uint8_t content[COUNTER_FILE_LENGTH];
    Job *const job = FindJob(blockId);
    Std_ReturnType result = E_NOT_OK;

    if ((job != NULL) && MakePath(path, &name, STORED))
    {
        result = ReadExact(path, content, sizeof(content));
        if (result == E_OK)
        {
            result = PickNewest(content, job, value);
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
    else
    {
        /* 番号の置き場がないか、名前を作れない */
    }
    return result;
}

/* 両方の欄が同じ値の、新しいファイルに置き換える */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    const FileName name = CounterFile(blockId);
    static uint8_t content[COUNTER_FILE_LENGTH];

    for (uint32_t i = 0U; i < SLOT_COUNT; i++)
    {
        MakeRecord(&content[i * SLOT_DISTANCE], value);
    }
    return Replace(&name, content, sizeof(content));
}

/* 1つの欄に上書きし、記憶装置まで書き込む */
static bool WriteSlot(uint16_t blockId, uint32_t slot, uint64_t value)
{
    const FileName name = CounterFile(blockId);
    char path[PATH_LENGTH];
    uint8_t record[RECORD_LENGTH];
    bool ok = false;

    MakeRecord(record, value);
    if (MakePath(path, &name, STORED))
    {
        const int file = open(path, O_WRONLY | O_CLOEXEC);

        if (file >= 0)
        {
            ok = (pwrite(file, record, sizeof(record), (off_t)slot * (off_t)SLOT_DISTANCE) ==
                  (ssize_t)sizeof(record)) &&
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
    const uint32_t times = job->both ? SLOT_COUNT : 1U;
    bool ok = true;

    for (uint32_t i = 0U; (i < times) && ok; i++)
    {
        ok = WriteSlot(job->blockId, job->next, job->value);
        if (ok)
        {
            job->next = SLOT_COUNT - 1U - job->next;
        }
        else
        {
            /* 書けない。確かな欄を残すため、次に書く欄を変えない */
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
        else
        {
            /* 頼みごとのない合図（止める合図など） */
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
    else
    {
        /* 頼めない。前の保存が終わっていないか、番号の置き場がない */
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
        (void)sem_post(&Jobs[i].wake);            /* 失敗は、数の上限を超えたときだけ。1回しか足さない */
        (void)pthread_join(Jobs[i].worker, NULL); /* 終わる所。続けられないので、結果は見ない */
        (void)sem_destroy(&Jobs[i].wake);         /* 同上 */
    }
    WorkerCount = 0U;
    Background = false;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    const FileName name = KeyFile(keyId);
    char path[PATH_LENGTH];
    uint8_t record[KEY_RECORD_LENGTH] = {0};
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, &name, STORED) && (ReadExact(path, record, sizeof(record)) == E_OK))
    {
        uint8_t wrong = 0U;

        for (size_t i = 0U; i < CSM_KEY_LENGTH; i++)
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
    const FileName name = KeyFile(keyId);
    uint8_t record[KEY_RECORD_LENGTH];
    Std_ReturnType result;

    for (size_t i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        record[i] = key[i];
        record[CSM_KEY_LENGTH + i] = (uint8_t)(key[i] ^ BYTE_MASK);
    }
    result = Replace(&name, record, sizeof(record));
    explicit_bzero(record, sizeof(record));
    return result;
}

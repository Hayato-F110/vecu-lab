/* 不揮発メモリーの模擬の単体テスト（SWR-013・SWR-014・SWR-024・SWR-031・SWR-032）。
 * ファイルを書く関数を差し替え（リンカーの --wrap）、呼ぶ順番と対象を見る・途中で止める・失敗させる */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <stddef.h>

#include "Bsw_Cfg.h"
#include "Csm_Types.h"
#include "NvM.h"
#include "Std_Types.h"
#include "unity.h"

#define BLOCK (7U)
#define OTHER (8U)
#define SLOT (4096U)
#define RECORD_LENGTH (16U) /* 1つの欄：番号と、その全ビットを反転した値 */
#define FILE_LENGTH (SLOT + RECORD_LENGTH)
#define RECORD_WORDS (2)
#define BITS_PER_BYTE (8U)
#define OWNER_ONLY (0600)
#define WAIT_US (1000U)
#define PATH_LENGTH (64)
#define CALLS_LENGTH (256)

const Bsw_EcuConfig Bsw_Ecu = {.name = "ecu_x"};

#define KEY (1U)
#define KEY_FILE_LENGTH (32U)
#define NO_STEP (99U)
#define KEY_STEPS (8U)   /* 鍵の保存で OS を呼ぶ回数。最後は、フォルダを閉じる */
#define RENAME_STEP (5U) /* そのうち、名前の置き換え。ここから新しい鍵になる */
/* 2つの欄に入れておく値と、そのあとに書く値 */
#define OLDER (5U)
#define NEWER (9U)
#define NEXT (10U)
#define AFTER_NEXT (11U)
#define SLOT_STEPS (4U) /* 欄を1つ書くときに OS を呼ぶ回数：開く・書く・確定する・閉じる */
#define HALF_WRITE (5U) /* 書き込みの途中で終わらせる場合 */

static char Folder[] = "/tmp/nvm_XXXXXX";
static char KeyFolder[] = "/tmp/key_XXXXXX";
static char KeyPath[PATH_LENGTH];
static const uint8_t OldKey[CSM_KEY_LENGTH] = {0x11U, 0x22U};
static const uint8_t NewKey[CSM_KEY_LENGTH] = {0xA5U, 0x5AU, 0x01U};

/* 差し替えた関数を、呼ばれた順に数える。Armed の間だけ働く */
static bool Armed;
static uint32_t Step;
static uint32_t FailAt;     /* この番号の呼び出しを失敗させる */
static uint32_t StopBefore; /* この番号の呼び出しの直前で、プロセスを終わらせる */
static uint32_t StopAfter;  /* 直後で終わらせる */
static bool HalfWrite;      /* 書き込みの途中で終わらせる */
static char Calls[CALLS_LENGTH];
static uint32_t FolderSyncs;
static bool FolderSyncFails;
static atomic_uint HeldSaves = 0U; /* 止めておく保存の、欄の先頭の値 */
static atomic_bool Holding = false;
static atomic_bool LateWake = false; /* 起こされた裏の処理を、止める合図のあとまで待たせる */

int __real_open(const char *path, int flags, ...);
int __wrap_open(const char *path, int flags, ...);
ssize_t __real_write(int file, const void *data, size_t length);
ssize_t __wrap_write(int file, const void *data, size_t length);
ssize_t __real_pwrite(int file, const void *data, size_t length, off_t offset);
ssize_t __wrap_pwrite(int file, const void *data, size_t length, off_t offset);
int __real_fsync(int file);
int __wrap_fsync(int file);
int __real_close(int file);
int __wrap_close(int file);
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to);
int __real_sem_wait(sem_t *semaphore);
int __wrap_sem_wait(sem_t *semaphore);
int __real_pthread_join(pthread_t thread, void **result);
int __wrap_pthread_join(pthread_t thread, void **result);

static bool SameFile(const struct stat *status, const char *path)
{
    struct stat other;

    return (stat(path, &other) == 0) && (other.st_ino == status->st_ino) && (other.st_dev == status->st_dev);
}

/* 開いているものの名前：鍵のフォルダ・カウンターのフォルダ・ふつうのファイル */
static const char *Target(int file)
{
    struct stat status;
    const char *name = "ほかのフォルダ";

    TEST_ASSERT_EQUAL_INT(0, fstat(file, &status));
    if (!S_ISDIR(status.st_mode))
    {
        name = "ファイル";
    }
    else if (SameFile(&status, KeyFolder))
    {
        name = "鍵のフォルダ";
    }
    else if (SameFile(&status, Folder))
    {
        name = "カウンターのフォルダ";
    }
    else
    {
        /* どちらでもない */
    }
    return name;
}

static void Record(const char *call, const char *target)
{
    (void)strcat(strcat(strcat(Calls, call), ":"), target); /* 失敗を返さない */
    (void)strcat(Calls, " ");                               /* 同上 */
}

/* 呼び出しの前に呼ぶ。失敗させるなら true */
static bool Before(void)
{
    Step++;
    if (Step == StopBefore)
    {
        _exit(0);
    }
    return Step == FailAt;
}

static void After(void)
{
    if (Step == StopAfter)
    {
        _exit(0);
    }
}

int __wrap_open(const char *path, int flags, ...)
{
    va_list arguments;
    unsigned int mode;
    int file = -1;

    va_start(arguments, flags);
    mode = ((flags & O_CREAT) != 0) ? va_arg(arguments, unsigned int) : 0U;
    va_end(arguments);
    if (!Armed)
    {
        file = __real_open(path, flags, mode);
    }
    else if (!Before())
    {
        file = __real_open(path, flags, mode);
        Record("open", Target(file));
        After();
    }
    else
    {
        errno = EACCES; /* 失敗させる。「ファイルがない」（ENOENT）とは違う理由にする */
    }
    return file;
}

ssize_t __wrap_write(int file, const void *data, size_t length)
{
    ssize_t result = -1;

    if (!Armed)
    {
        result = __real_write(file, data, length);
    }
    else if (!Before())
    {
        if (HalfWrite)
        {
            (void)__real_write(file, data, length / 2U); /* 書けた長さは、読む側で確かめる */
            _exit(0);
        }
        Record("write", Target(file));
        result = __real_write(file, data, length);
        After();
    }
    else
    {
        /* 失敗させる */
    }
    return result;
}

ssize_t __wrap_pwrite(int file, const void *data, size_t length, off_t offset)
{
    ssize_t result = -1;

    if (!Armed)
    {
        uint64_t value = 0U;

        (void)memcpy(&value, data, (length < sizeof(value)) ? length : sizeof(value));
        while (atomic_load(&Holding) && (value == atomic_load(&HeldSaves)))
        {
            (void)usleep(WAIT_US); /* 早く起きても、待つ条件を見直す */
        }
        result = __real_pwrite(file, data, length, offset);
    }
    else if (!Before())
    {
        if (HalfWrite)
        {
            (void)__real_pwrite(file, data, length / 2U, offset); /* 書けた長さは、読む側で確かめる */
            _exit(0);
        }
        Record("pwrite", (offset == 0) ? "0" : "1");
        result = __real_pwrite(file, data, length, offset);
        After();
    }
    else
    {
        (void)__real_pwrite(file, data, length / 2U, offset); /* 途中まで書いて失敗した */
    }
    return result;
}

int __wrap_fsync(int file)
{
    struct stat status;
    int result = 0;

    TEST_ASSERT_EQUAL_INT(0, fstat(file, &status));
    if (S_ISDIR(status.st_mode))
    {
        FolderSyncs++;
        result = FolderSyncFails ? -1 : 0;
    }
    if (Armed)
    {
        result = Before() ? -1 : 0;
        Record("fsync", Target(file));
        After();
    }
    return result;
}

int __wrap_close(int file)
{
    int result;

    if (Armed)
    {
        const bool fail = Before();

        Record("close", Target(file));
        result = __real_close(file);
        result = fail ? -1 : result;
        After();
    }
    else
    {
        result = __real_close(file);
    }
    return result;
}

int __wrap_rename(const char *from, const char *to)
{
    int result = -1;

    if (!Armed)
    {
        result = __real_rename(from, to);
    }
    else if (!Before())
    {
        TEST_ASSERT_EQUAL_STRING(KeyPath, to);
        Record("rename", "鍵");
        result = __real_rename(from, to);
        After();
    }
    else
    {
        /* 失敗させる */
    }
    return result;
}

static void Arm(void)
{
    Step = 0U;
    Calls[0] = '\0';
    Armed = true;
}

void setUp(void)
{
    Armed = false;
    FailAt = NO_STEP;
    StopBefore = NO_STEP;
    StopAfter = NO_STEP;
    HalfWrite = false;
    FolderSyncs = 0U;
    FolderSyncFails = false;
    TEST_ASSERT_EQUAL_INT(0, setenv("VECU_NVM_DIR", Folder, 1));
    TEST_ASSERT_EQUAL_INT(0, setenv("VECU_KEY_DIR", KeyFolder, 1));
}

void tearDown(void)
{
}

static void SWR013_missing_block_is_factory_state(void)
{
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_UINT8(E_NO_DATA, NvM_ReadCounter(BLOCK, &value));
}

static void SWR013_missing_folder_is_an_error(void)
{
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_INT(0, setenv("VECU_NVM_DIR", "/tmp/nvm_no_such_folder", 1));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
}

/* あるのに読めないファイルを、工場出荷の状態（カウンター 0）とみなすと、再送を受け入れてしまう */
static void SWR013_unreadable_file_is_not_factory_state(void)
{
    uint64_t value = 0U;

    FailAt = 1U;
    Arm();
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
}

static void SWR013_no_folder_setting_is_an_error(void)
{
    uint8_t key[CSM_KEY_LENGTH];
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_INT(0, unsetenv("VECU_NVM_DIR"));
    TEST_ASSERT_EQUAL_INT(0, unsetenv("VECU_KEY_DIR"));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteCounter(BLOCK, 1U));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteKey(KEY, NewKey));
}

static void SWR013_write_also_syncs_folder(void)
{
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(BLOCK, 42U));
    TEST_ASSERT_EQUAL_UINT32(1U, FolderSyncs);
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadCounter(BLOCK, &value));
    TEST_ASSERT_TRUE(value == 42U);
}

static void SWR013_folder_sync_failure_is_reported(void)
{
    FolderSyncFails = true;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteCounter(BLOCK, 43U));
}

/* 仕様の形：鍵 16 バイトと、全ビットを反転した 16 バイト。NvM.c を使わずに書く */
static void WriteKeyFile(const uint8_t *key, size_t length)
{
    uint8_t record[KEY_FILE_LENGTH + 1U] = {0};
    int file;

    for (uint32_t i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        record[i] = key[i];
        record[CSM_KEY_LENGTH + i] = (uint8_t)~key[i];
    }
    file = open(KeyPath, O_WRONLY | O_CREAT | O_TRUNC, OWNER_ONLY);
    TEST_ASSERT_TRUE(file >= 0);
    TEST_ASSERT_TRUE(write(file, record, length) == (ssize_t)length);
    TEST_ASSERT_EQUAL_INT(0, close(file));
}

/* 前の鍵なら 0、新しい鍵なら 1。どちらでもなければ落とす */
static int StoredKey(void)
{
    uint8_t key[CSM_KEY_LENGTH] = {0};
    const bool readable = NvM_ReadKey(KEY, key) == E_OK;
    const bool isNew = memcmp(key, NewKey, sizeof(key)) == 0;

    TEST_ASSERT_TRUE(readable);
    TEST_ASSERT_TRUE(isNew || (memcmp(key, OldKey, sizeof(key)) == 0));
    return isNew ? 1 : 0;
}

static void SWR031_store_calls_in_order(void)
{
    uint8_t expected[KEY_FILE_LENGTH];
    uint8_t actual[KEY_FILE_LENGTH];
    int file;

    WriteKeyFile(NewKey, KEY_FILE_LENGTH);
    file = open(KeyPath, O_RDONLY);
    TEST_ASSERT_TRUE(read(file, expected, sizeof(expected)) == (ssize_t)sizeof(expected));
    (void)close(file); /* 読むだけなので、失う内容はない */
    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    Arm();
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
    Armed = false;
    TEST_ASSERT_EQUAL_STRING("open:ファイル write:ファイル fsync:ファイル close:ファイル rename:鍵 "
                             "open:鍵のフォルダ fsync:鍵のフォルダ close:鍵のフォルダ ",
                             Calls);
    file = open(KeyPath, O_RDONLY);
    TEST_ASSERT_TRUE(read(file, actual, sizeof(actual)) == (ssize_t)sizeof(actual));
    (void)close(file); /* 読むだけなので、失う内容はない */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, sizeof(expected));
}

/* 子プロセスを途中で終わらせ、残ったファイルを読む */
static int KeyAfterStop(void)
{
    int status = -1;
    const pid_t child = fork();

    TEST_ASSERT_TRUE(child >= 0);
    if (child == 0)
    {
        Arm();
        (void)NvM_WriteKey(KEY, NewKey); /* 途中で止まるので、戻らない */
        _exit(1);                        /* 止まらずに終わった */
    }
    TEST_ASSERT_TRUE(waitpid(child, &status, 0) == child);
    TEST_ASSERT_EQUAL_INT(0, status);
    return StoredKey();
}

static void SWR031_stop_at_every_step_leaves_one_valid_key(void)
{
    for (uint32_t step = 1U; step <= KEY_STEPS; step++)
    {
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        StopBefore = step;
        StopAfter = NO_STEP;
        TEST_ASSERT_EQUAL_INT((step <= RENAME_STEP) ? 0 : 1, KeyAfterStop());
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        StopBefore = NO_STEP;
        StopAfter = step;
        TEST_ASSERT_EQUAL_INT((step < RENAME_STEP) ? 0 : 1, KeyAfterStop());
    }
    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    StopAfter = NO_STEP;
    HalfWrite = true;
    TEST_ASSERT_EQUAL_INT(0, KeyAfterStop());
    /* 途中のファイルが残っていても、次の更新は通る */
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
    TEST_ASSERT_EQUAL_INT(1, StoredKey());
}

static void SWR031_failure_at_every_step_is_reported(void)
{
    /* 最後（フォルダを閉じる）の失敗だけは、書き込みに関係しない */
    for (uint32_t step = 1U; step < KEY_STEPS; step++)
    {
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        FailAt = step;
        Arm();
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteKey(KEY, NewKey));
        Armed = false;
        TEST_ASSERT_EQUAL_INT((step <= RENAME_STEP) ? 0 : 1, StoredKey());
        TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
        TEST_ASSERT_EQUAL_INT(1, StoredKey());
    }
}

static void SWR032_any_flipped_bit_is_detected(void)
{
    uint8_t key[CSM_KEY_LENGTH];

    for (uint32_t bit = 0U; bit < (KEY_FILE_LENGTH * BITS_PER_BYTE); bit++)
    {
        uint8_t value;
        int file;

        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        file = open(KeyPath, O_RDWR);
        TEST_ASSERT_TRUE(pread(file, &value, 1U, (off_t)(bit / BITS_PER_BYTE)) == 1);
        value ^= (uint8_t)(1U << (bit % BITS_PER_BYTE));
        TEST_ASSERT_TRUE(pwrite(file, &value, 1U, (off_t)(bit / BITS_PER_BYTE)) == 1);
        (void)close(file); /* 書けたかは、次に読む側で確かめる */
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
    }
    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    TEST_ASSERT_EQUAL_INT(0, StoredKey());
}

static void SWR032_missing_or_wrong_length_is_detected(void)
{
    static const size_t lengths[] = {0U, 16U, 31U, 33U};
    uint8_t key[CSM_KEY_LENGTH];

    for (uint32_t i = 0U; i < (sizeof(lengths) / sizeof(lengths[0])); i++)
    {
        WriteKeyFile(OldKey, lengths[i]);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
    }
    TEST_ASSERT_EQUAL_INT(0, unlink(KeyPath));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
}

/* ---- 2つの欄（SWR-013） ---- */

static const char *CounterPath(void)
{
    static char path[PATH_LENGTH];

    TEST_ASSERT_TRUE(snprintf(path, sizeof(path), "%s/counter_ecu_x_%u.bin", Folder, BLOCK) > 0);
    return path;
}

/* 仕様の形：0 と 4096 バイト目に、値とその反転。NvM.c を使わずに書く */
static void WriteSlots(uint64_t first, uint64_t second)
{
    const uint64_t records[2][RECORD_WORDS] = {{first, ~first}, {second, ~second}};
    const int file = open(CounterPath(), O_WRONLY | O_CREAT | O_TRUNC, OWNER_ONLY);

    TEST_ASSERT_TRUE(pwrite(file, records[0], RECORD_LENGTH, 0) == (ssize_t)RECORD_LENGTH);
    TEST_ASSERT_TRUE(pwrite(file, records[1], RECORD_LENGTH, SLOT) == (ssize_t)RECORD_LENGTH);
    (void)close(file); /* 書けたかは、次に読む側で確かめる */
}

static uint64_t SlotValue(off_t offset)
{
    uint64_t record[RECORD_WORDS];
    const int file = open(CounterPath(), O_RDONLY);

    TEST_ASSERT_TRUE(pread(file, record, RECORD_LENGTH, offset) == (ssize_t)RECORD_LENGTH);
    (void)close(file); /* 読むだけなので、失う内容はない */
    TEST_ASSERT_TRUE(record[0] == ~record[1]);
    return record[0];
}

static void FlipBit(off_t offset, uint32_t bit)
{
    uint8_t value;
    const int file = open(CounterPath(), O_RDWR);

    TEST_ASSERT_TRUE(pread(file, &value, 1U, offset + (off_t)(bit / BITS_PER_BYTE)) == 1);
    value ^= (uint8_t)(1U << (bit % BITS_PER_BYTE));
    TEST_ASSERT_TRUE(pwrite(file, &value, 1U, offset + (off_t)(bit / BITS_PER_BYTE)) == 1);
    (void)close(file); /* 書けたかは、次に読む側で確かめる */
}

static uint64_t Stored(void)
{
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadCounter(BLOCK, &value));
    return value;
}

static void SWR013_reads_larger_valid_slot(void)
{
    uint64_t value = 0U;

    WriteSlots(OLDER, NEWER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    WriteSlots(NEWER, OLDER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    for (uint32_t bit = 0U; bit < (RECORD_LENGTH * BITS_PER_BYTE); bit++)
    {
        WriteSlots(NEWER, OLDER);
        FlipBit(0, bit);
        TEST_ASSERT_EQUAL_UINT64(OLDER, Stored()); /* 壊れた欄は使わない */
        FlipBit(SLOT, bit);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
    }
}

static void SWR013_wrong_file_length_is_an_error(void)
{
    static const off_t lengths[] = {0, 16, SLOT, FILE_LENGTH - 1, FILE_LENGTH + 1};
    uint64_t value = 0U;

    for (uint32_t i = 0U; i < (sizeof(lengths) / sizeof(lengths[0])); i++)
    {
        WriteSlots(3U, 4U);
        TEST_ASSERT_EQUAL_INT(0, truncate(CounterPath(), lengths[i])); /* 16：欄が1つだけの長さ */
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
    }
}

static void SWR013_start_value_is_in_both_slots(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(BLOCK, 42U));
    TEST_ASSERT_EQUAL_UINT64(42U, SlotValue(0));
    TEST_ASSERT_EQUAL_UINT64(42U, SlotValue(SLOT));
}

/* 新しいほうの欄は残し、古いほうに上書きする */
static void SWR013_overwrites_older_slot_in_order(void)
{
    WriteSlots(OLDER, NEWER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    Arm();
    NvM_RequestCounter(BLOCK, NEXT, false);
    Armed = false;
    TEST_ASSERT_EQUAL_INT(NVM_DONE, NvM_GetStatus(BLOCK));
    TEST_ASSERT_EQUAL_STRING("open:ファイル pwrite:0 fsync:ファイル close:ファイル ", Calls);
    NvM_RequestCounter(BLOCK, AFTER_NEXT, false);
    TEST_ASSERT_EQUAL_UINT64(NEXT, SlotValue(0));
    TEST_ASSERT_EQUAL_UINT64(AFTER_NEXT, SlotValue(SLOT));
}

static void SWR014_both_slots_survive_one_broken_slot(void)
{
    WriteSlots(OLDER, NEWER);
    TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
    Arm();
    NvM_RequestCounter(BLOCK, 20U, true);
    Armed = false;
    TEST_ASSERT_EQUAL_INT(NVM_DONE, NvM_GetStatus(BLOCK));
    TEST_ASSERT_EQUAL_STRING("open:ファイル pwrite:0 fsync:ファイル close:ファイル "
                             "open:ファイル pwrite:1 fsync:ファイル close:ファイル ",
                             Calls);
    FlipBit(0, 3U);
    TEST_ASSERT_EQUAL_UINT64(20U, Stored());
}

/* どこで失敗しても知らせ、確かな値が残る。もう一度頼むと、同じ欄に書き直す */
static void SWR013_failure_at_every_step_keeps_a_valid_slot(void)
{
    for (uint32_t both = 0U; both < 2U; both++)
    {
        for (uint32_t step = 1U; step <= ((both == 0U) ? SLOT_STEPS : (2U * SLOT_STEPS)); step++)
        {
            WriteSlots(NEWER, OLDER);
            TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
            FailAt = step;
            Arm();
            NvM_RequestCounter(BLOCK, NEXT, both == 1U);
            Armed = false;
            TEST_ASSERT_EQUAL_INT(NVM_FAILED, NvM_GetStatus(BLOCK));
            if (step <= SLOT_STEPS)
            {
                TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(0));
                Arm(); /* 続けて失敗しても、確かな欄には書かない */
                NvM_RequestCounter(BLOCK, NEXT, both == 1U);
                Armed = false;
                TEST_ASSERT_EQUAL_INT(NVM_FAILED, NvM_GetStatus(BLOCK));
                TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(0));
            }
            NvM_RequestCounter(BLOCK, AFTER_NEXT, both == 1U);
            TEST_ASSERT_EQUAL_INT(NVM_DONE, NvM_GetStatus(BLOCK));
            TEST_ASSERT_EQUAL_UINT64(AFTER_NEXT, Stored());
        }
    }
}

static void SWR013_stop_at_every_step_leaves_old_or_new(void)
{
    for (uint32_t step = 1U; step <= HALF_WRITE; step++)
    {
        int status = -1;
        pid_t child;

        WriteSlots(NEWER, OLDER);
        TEST_ASSERT_EQUAL_UINT64(NEWER, Stored());
        child = fork();
        TEST_ASSERT_TRUE(child >= 0);
        if (child == 0)
        {
            StopAfter = (step <= SLOT_STEPS) ? step : NO_STEP;
            HalfWrite = step == HALF_WRITE;
            Arm();
            NvM_RequestCounter(BLOCK, NEXT, false);
            _exit(1);
        }
        TEST_ASSERT_TRUE(waitpid(child, &status, 0) == child);
        TEST_ASSERT_EQUAL_INT(0, status);
        TEST_ASSERT_EQUAL_UINT64(((step == 1U) || (step == HALF_WRITE)) ? NEWER : NEXT, Stored());
    }
}

/* ---- 裏で進む保存（SWR-024） ---- */

int __wrap_sem_wait(sem_t *semaphore)
{
    const int result = __real_sem_wait(semaphore);

    while (atomic_load(&LateWake))
    {
        (void)usleep(100U); /* 早く起きても、待つ条件を見直す */
    }
    return result;
}

/* NvM_Stop は、止める合図を出してから、裏の処理の終わりを待つ。ここに来たら、合図はもう出ている */
int __wrap_pthread_join(pthread_t thread, void **result)
{
    atomic_store(&LateWake, false);
    return __real_pthread_join(thread, result);
}

static NvM_Status WaitFor(uint16_t blockId)
{
    for (uint32_t i = 0U; (i < 5000U) && (NvM_GetStatus(blockId) == NVM_BUSY); i++)
    {
        (void)usleep(WAIT_US); /* 早く起きても、待つ条件を見直す */
    }
    return NvM_GetStatus(blockId);
}

static void SWR024_saves_in_background_independently(void)
{
    uint64_t value = 0U;

    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(BLOCK, 1U));
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(OTHER, 1U));
    TEST_ASSERT_EQUAL_UINT64(1U, Stored());
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadCounter(OTHER, &value));
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start());
    atomic_store(&HeldSaves, 77U);
    atomic_store(&Holding, true);
    NvM_RequestCounter(BLOCK, 77U, true); /* 待たずに戻る */
    TEST_ASSERT_EQUAL_INT(NVM_BUSY, NvM_GetStatus(BLOCK));
    NvM_RequestCounter(BLOCK, 78U, true); /* 途中の保存の値を変えない */
    NvM_RequestCounter(OTHER, 2U, false); /* 別のメッセージの保存は、待たされない */
    TEST_ASSERT_EQUAL_INT(NVM_DONE, WaitFor(OTHER));
    TEST_ASSERT_EQUAL_INT(NVM_BUSY, NvM_GetStatus(BLOCK));
    atomic_store(&Holding, false);
    TEST_ASSERT_EQUAL_INT(NVM_DONE, WaitFor(BLOCK));
    TEST_ASSERT_EQUAL_UINT64(77U, SlotValue(0));
    TEST_ASSERT_EQUAL_UINT64(77U, SlotValue(SLOT));
    for (uint32_t i = 80U; i < 280U; i++)
    {
        NvM_RequestCounter(BLOCK, i, false);
        TEST_ASSERT_EQUAL_INT(NVM_DONE, WaitFor(BLOCK));
    }
    /* 頼まれた保存を終えてから止まる。
     * 裏の処理が合図より先に終えると、残して止まる誤りが見えないので、待たせる */
    atomic_store(&LateWake, true);
    NvM_RequestCounter(BLOCK, 300U, false);
    NvM_Stop();
    TEST_ASSERT_EQUAL_INT(NVM_DONE, NvM_GetStatus(BLOCK));
    TEST_ASSERT_EQUAL_UINT64(300U, Stored());
}

int main(void)
{
    if ((mkdtemp(Folder) == NULL) || (mkdtemp(KeyFolder) == NULL) ||
        (snprintf(KeyPath, sizeof(KeyPath), "%s/key_ecu_x_%u.bin", KeyFolder, KEY) < 0))
    {
        return EXIT_FAILURE;
    }
    UNITY_BEGIN();
    RUN_TEST(SWR013_missing_block_is_factory_state);
    RUN_TEST(SWR013_missing_folder_is_an_error);
    RUN_TEST(SWR013_unreadable_file_is_not_factory_state);
    RUN_TEST(SWR013_no_folder_setting_is_an_error);
    RUN_TEST(SWR013_write_also_syncs_folder);
    RUN_TEST(SWR013_folder_sync_failure_is_reported);
    RUN_TEST(SWR031_store_calls_in_order);
    RUN_TEST(SWR031_stop_at_every_step_leaves_one_valid_key);
    RUN_TEST(SWR031_failure_at_every_step_is_reported);
    RUN_TEST(SWR032_any_flipped_bit_is_detected);
    RUN_TEST(SWR032_missing_or_wrong_length_is_detected);
    RUN_TEST(SWR013_reads_larger_valid_slot);
    RUN_TEST(SWR013_wrong_file_length_is_an_error);
    RUN_TEST(SWR013_start_value_is_in_both_slots);
    RUN_TEST(SWR013_overwrites_older_slot_in_order);
    RUN_TEST(SWR014_both_slots_survive_one_broken_slot);
    RUN_TEST(SWR013_failure_at_every_step_keeps_a_valid_slot);
    RUN_TEST(SWR013_stop_at_every_step_leaves_old_or_new);
    RUN_TEST(SWR024_saves_in_background_independently);
    return UNITY_END();
}

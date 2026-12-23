/* 不揮発メモリーの模擬の単体テスト（SWR-013・SWR-014・SWR-031・SWR-032）。
 * ファイルを書く関数を差し替え（リンカーの --wrap）、呼ぶ順番と対象を見る・途中で止める・失敗させる */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "Bsw.h"
#include "unity.h"

#define BLOCK (7U)

const char *const Bsw_EcuName = "ecu_x";

#define KEY (1U)
#define KEY_FILE_LENGTH (32U)
#define NO_STEP (99U)

static char Folder[] = "/tmp/nvm_XXXXXX";
static char KeyFolder[] = "/tmp/key_XXXXXX";
static char KeyPath[64];
static const uint8_t OldKey[CSM_KEY_LENGTH] = {0x11U, 0x22U};
static const uint8_t NewKey[CSM_KEY_LENGTH] = {0xA5U, 0x5AU, 0x01U};

/* 差し替えた関数を、呼ばれた順に数える。Armed の間だけ働く */
static bool Armed;
static uint32_t Step;
static uint32_t FailAt;     /* この番号の呼び出しを失敗させる */
static uint32_t StopBefore; /* この番号の呼び出しの直前で、プロセスを終わらせる */
static uint32_t StopAfter;  /* 直後で終わらせる */
static bool HalfWrite;      /* 書き込みの途中で終わらせる */
static char Calls[256];
static uint32_t FolderSyncs;
static bool FolderSyncFails;

int __real_open(const char *path, int flags, ...);
int __wrap_open(const char *path, int flags, ...);
ssize_t __real_write(int file, const void *data, size_t length);
ssize_t __wrap_write(int file, const void *data, size_t length);
int __real_fsync(int file);
int __wrap_fsync(int file);
int __real_close(int file);
int __wrap_close(int file);
int __real_rename(const char *from, const char *to);
int __wrap_rename(const char *from, const char *to);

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
    (void)strcat(strcat(strcat(Calls, call), ":"), target);
    (void)strcat(Calls, " ");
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
            (void)__real_write(file, data, length / 2U);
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
    (void)setenv("VECU_NVM_DIR", Folder, 1);
    (void)setenv("VECU_KEY_DIR", KeyFolder, 1);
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

    (void)setenv("VECU_NVM_DIR", "/tmp/nvm_no_such_folder", 1);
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

    (void)unsetenv("VECU_NVM_DIR");
    (void)unsetenv("VECU_KEY_DIR");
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
    file = open(KeyPath, O_WRONLY | O_CREAT | O_TRUNC, 0600);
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
    (void)close(file);
    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    Arm();
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
    Armed = false;
    TEST_ASSERT_EQUAL_STRING("open:ファイル write:ファイル fsync:ファイル close:ファイル rename:鍵 "
                             "open:鍵のフォルダ fsync:鍵のフォルダ close:鍵のフォルダ ",
                             Calls);
    file = open(KeyPath, O_RDONLY);
    TEST_ASSERT_TRUE(read(file, actual, sizeof(actual)) == (ssize_t)sizeof(actual));
    (void)close(file);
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
        (void)NvM_WriteKey(KEY, NewKey);
        _exit(1); /* 止まらずに終わった */
    }
    TEST_ASSERT_TRUE(waitpid(child, &status, 0) == child);
    TEST_ASSERT_EQUAL_INT(0, status);
    return StoredKey();
}

static void SWR031_stop_at_every_step_leaves_one_valid_key(void)
{
    /* 8つの呼び出しのうち、5番目が名前の置き換え */
    for (uint32_t step = 1U; step <= 8U; step++)
    {
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        StopBefore = step;
        StopAfter = NO_STEP;
        TEST_ASSERT_EQUAL_INT((step <= 5U) ? 0 : 1, KeyAfterStop());
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        StopBefore = NO_STEP;
        StopAfter = step;
        TEST_ASSERT_EQUAL_INT((step < 5U) ? 0 : 1, KeyAfterStop());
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
    for (uint32_t step = 1U; step <= 7U; step++)
    {
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        FailAt = step;
        Arm();
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteKey(KEY, NewKey));
        Armed = false;
        TEST_ASSERT_EQUAL_INT((step <= 5U) ? 0 : 1, StoredKey());
        TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
        TEST_ASSERT_EQUAL_INT(1, StoredKey());
    }
}

static void SWR032_any_flipped_bit_is_detected(void)
{
    uint8_t key[CSM_KEY_LENGTH];

    for (uint32_t bit = 0U; bit < (KEY_FILE_LENGTH * 8U); bit++)
    {
        uint8_t value;
        int file;

        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        file = open(KeyPath, O_RDWR);
        TEST_ASSERT_TRUE(pread(file, &value, 1U, (off_t)(bit / 8U)) == 1);
        value ^= (uint8_t)(1U << (bit % 8U));
        TEST_ASSERT_TRUE(pwrite(file, &value, 1U, (off_t)(bit / 8U)) == 1);
        (void)close(file);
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
    return UNITY_END();
}

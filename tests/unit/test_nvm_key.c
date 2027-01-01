/* 鍵の保存の単体テスト（SWR-013・SWR-031・SWR-032・SWR-046）。差し替えは nvm_bench.h */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Csm_Types.h"
#include "NvM.h"
#include "Std_Types.h"
#include "nvm_bench.h"
#include "unity.h"

#define KEY (1U)
#define KEY_FILE_LENGTH (32U)
#define TOO_LONG (33U)
#define FILE_BITS (256U)
#define KEY_STEPS (9U)   /* 鍵の保存で OS を呼ぶ回数。最後は、フォルダを閉じる */
#define RENAME_STEP (6U) /* そのうち、名前の置き換え。ここから新しい鍵になる */
#define WRONG_LENGTHS (4U)
#define OWNER_ONLY (0600)
#define CREATE (577)
#define FOR_EVERYONE (0666)
#define PERMISSION_BITS (0777U)
#define PATH_LENGTH (128U)
#define SUFFIX_LENGTH (4U)
#define SUFFIX_SIZE (5U) /* 終わりの文字も入れた大きさ */
#define ENV_FOLDER ("VECU_NVM_DIR")
#define ENV_KEY_FOLDER ("VECU_KEY_DIR")
#define ANY_COUNTER (1U)
#define ZERO_FILL (0)
#define FIRST_BYTE (0U)
#define NEW_SUFFIX (".new")
#define TARGET_FORMAT ("%s/target")
#define TEXT_NO_FOLDER ("仮のフォルダを作れない\n")

static void constants_agree(void);
static void WriteKeyFile(const uint8_t *key, uint32_t length);
static void ReadKeyFile(uint8_t *record);
static void ExpectStoredKey(uint8_t isNew);
static void SWR013_no_folder_setting_is_an_error(void);
static void SWR031_store_calls_in_order(void);
static void SWR031_stop_at_every_step_leaves_one_valid_key(void);
static void SWR031_failure_at_every_step_is_reported(void);
static void SWR032_any_flipped_bit_is_detected(void);
static void SWR032_missing_or_wrong_length_is_detected(void);
static void NewPath(char *path);
static void SWR046_new_file_is_always_private(void);
static void SWR046_does_not_open_existing_new_file(void);
static void RunAll(void);
static void ExpectAfterStop(uint32_t before, uint32_t after, uint8_t isNew);

static const uint8_t OldKey[CSM_KEY_LENGTH] = {0x11U, 0x22U};
static const uint8_t NewKey[CSM_KEY_LENGTH] = {0xA5U, 0x5AU, 0x01U};
static const struct stat NoStatus = {.st_size = 0};

void setUp(void)
{
    Bench_Reset();
}

void tearDown(void)
{
    Disarm();
}

static void SWR013_no_folder_setting_is_an_error(void)
{
    static uint8_t key[CSM_KEY_LENGTH];
    static uint64_t value;

    value = 0U;
    TEST_ASSERT_EQUAL_INT(0, unsetenv(ENV_FOLDER));
    TEST_ASSERT_EQUAL_INT(0, unsetenv(ENV_KEY_FOLDER));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadCounter(BLOCK, &value));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteCounter(BLOCK, ANY_COUNTER));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteKey(KEY, NewKey));
    explicit_bzero(key, CSM_KEY_LENGTH);
    value = 0U;
}

/* 仕様の形：鍵 16 バイトと、全ビットを反転した 16 バイト。NvM の部品を使わずに書く */
static void WriteKeyFile(const uint8_t *key, uint32_t length)
{
    static uint8_t record[TOO_LONG];
    const char *path;
    uint32_t i;
    ssize_t written;
    int file;

    TEST_ASSERT_NOT_NULL(key);
    path = Bench_KeyPath();
    (void)memset(record, ZERO_FILL, TOO_LONG);
    for (i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        record[i] = key[i];
        record[CSM_KEY_LENGTH + i] = (uint8_t)~key[i];
    }
    file = open(path, CREATE, OWNER_ONLY);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(0, file);
    written = write(file, record, length);
    TEST_ASSERT_EQUAL_INT64(length, written);
    TEST_ASSERT_EQUAL_INT(0, close(file));
    explicit_bzero(record, TOO_LONG);
}

static void ReadKeyFile(uint8_t *record)
{
    const char *path;
    ssize_t length;
    int file;

    TEST_ASSERT_NOT_NULL(record);
    path = Bench_KeyPath();
    file = open(path, O_RDONLY);
    length = read(file, record, KEY_FILE_LENGTH);
    (void)close(file); /* 読むだけなので、失う内容はない */
    TEST_ASSERT_EQUAL_INT64(KEY_FILE_LENGTH, length);
}

/* 読める鍵が、前の鍵か新しい鍵のどちらかで、それが isNew のとおりか */
static void ExpectStoredKey(uint8_t isNew)
{
    static uint8_t key[CSM_KEY_LENGTH];

    (void)memset(key, ZERO_FILL, CSM_KEY_LENGTH);
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadKey(KEY, key));
    if (isNew == TRUE)
    {
        TEST_ASSERT_EQUAL_UINT8_ARRAY(NewKey, key, CSM_KEY_LENGTH);
    }
    else
    {
        TEST_ASSERT_EQUAL_UINT8_ARRAY(OldKey, key, CSM_KEY_LENGTH);
    }
    explicit_bzero(key, CSM_KEY_LENGTH);
}

static void SWR031_store_calls_in_order(void)
{
    static uint8_t expected[KEY_FILE_LENGTH];
    static uint8_t actual[KEY_FILE_LENGTH];

    WriteKeyFile(NewKey, KEY_FILE_LENGTH);
    ReadKeyFile(expected);
    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    Arm();
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
    Disarm();
    TEST_ASSERT_EQUAL_STRING("unlink:仮 open:ファイル write:ファイル fsync:ファイル close:ファイル rename:鍵 "
                             "open:鍵のフォルダ fsync:鍵のフォルダ close:鍵のフォルダ ",
                             Bench_Calls());
    ReadKeyFile(actual);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, actual, KEY_FILE_LENGTH);
    explicit_bzero(expected, KEY_FILE_LENGTH);
    explicit_bzero(actual, KEY_FILE_LENGTH);
}

void Bench_ActInChild(void)
{
    (void)NvM_WriteKey(KEY, NewKey); /* 途中で止まるので、戻らない */
}

/* before の段の前か、after の段のあとで止めたとき、残っている鍵を見る */
static void ExpectAfterStop(uint32_t before, uint32_t after, uint8_t isNew)
{
    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    Bench_SetStopBefore(before);
    Bench_SetStopAfter(after);
    Bench_StopInChild();
    ExpectStoredKey(isNew);
}

static void SWR031_stop_at_every_step_leaves_one_valid_key(void)
{
    uint32_t i;
    uint32_t step;
    uint8_t beforeIsNew;
    uint8_t afterIsNew;

    beforeIsNew = FALSE;
    for (i = 0U; i < KEY_STEPS; i++)
    {
        step = i + 1U;
        /* 名前を替える段が終わってから止まれば、新しい鍵になる */
        if (step >= RENAME_STEP)
        {
            afterIsNew = TRUE;
        }
        else
        {
            afterIsNew = FALSE;
        }
        ExpectAfterStop(step, NO_STEP, beforeIsNew);
        ExpectAfterStop(NO_STEP, step, afterIsNew);
        beforeIsNew = afterIsNew; /* 次の段の前は、この段のあと */
    }
    Bench_SetHalfWrite(TRUE);
    ExpectAfterStop(NO_STEP, NO_STEP, FALSE);
    /* 途中のファイルが残っていても、次の更新は通る */
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
    ExpectStoredKey(TRUE);
}

static void SWR031_failure_at_every_step_is_reported(void)
{
    uint32_t step;
    uint8_t isNew;

    /* 最後（フォルダを閉じる）の失敗だけは、書き込みに関係しない */
    for (step = 1U; step < KEY_STEPS; step++)
    {
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        Bench_SetFailAt(step);
        Arm();
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteKey(KEY, NewKey));
        Disarm();
        if (step > RENAME_STEP)
        {
            isNew = TRUE;
        }
        else
        {
            isNew = FALSE;
        }
        ExpectStoredKey(isNew);
        TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
        ExpectStoredKey(TRUE);
    }
}

static void SWR032_any_flipped_bit_is_detected(void)
{
    static uint8_t key[CSM_KEY_LENGTH];
    const char *path;
    uint32_t bit;

    path = Bench_KeyPath();
    for (bit = 0U; bit < FILE_BITS; bit++)
    {
        WriteKeyFile(OldKey, KEY_FILE_LENGTH);
        Bench_FlipBit(path, FIRST_BYTE, bit);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
    }
    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    ExpectStoredKey(FALSE);
    explicit_bzero(key, CSM_KEY_LENGTH);
}

static void SWR032_missing_or_wrong_length_is_detected(void)
{
    static const uint32_t lengths[WRONG_LENGTHS] = {0U, 16U, 31U, TOO_LONG};
    static uint8_t key[CSM_KEY_LENGTH];
    const char *path;
    uint32_t i;

    path = Bench_KeyPath();
    for (i = 0U; i < WRONG_LENGTHS; i++)
    {
        WriteKeyFile(OldKey, lengths[i]);
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
    }
    TEST_ASSERT_EQUAL_INT(0, unlink(path));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_ReadKey(KEY, key));
    explicit_bzero(key, CSM_KEY_LENGTH);
}

/* 仮のファイルの名前：保存先の「.bin」を「.new」に替えたもの */
static void NewPath(char *path)
{
    const char *stored;
    size_t length;
    size_t stem;

    TEST_ASSERT_NOT_NULL(path);
    stored = Bench_KeyPath();
    length = strlen(stored);
    TEST_ASSERT_LESS_THAN_size_t(PATH_LENGTH, length);
    stem = length - SUFFIX_LENGTH;
    (void)memcpy(path, stored, stem);
    (void)memcpy(&path[stem], NEW_SUFFIX, SUFFIX_SIZE);
}

/* 先に置かれた仮のファイルの権限のまま鍵を書くと、ほかの人が鍵を読める */
static void SWR046_new_file_is_always_private(void)
{
    static char path[PATH_LENGTH];
    static struct stat status;
    const char *stored;
    int file;

    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    NewPath(path);
    file = open(path, CREATE, OWNER_ONLY);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(0, file);
    TEST_ASSERT_EQUAL_INT(0, fchmod(file, FOR_EVERYONE));
    TEST_ASSERT_EQUAL_INT(0, close(file));
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey));
    stored = Bench_KeyPath();
    TEST_ASSERT_EQUAL_INT(0, stat(stored, &status));
    TEST_ASSERT_EQUAL_UINT32(OWNER_ONLY, status.st_mode & PERMISSION_BITS);
    ExpectStoredKey(TRUE);
    explicit_bzero(path, PATH_LENGTH);
    status = NoStatus;
}

/* 消してから開くまでの間に、リンクを置かれた。リンクの先に、鍵を書かない */
static void SWR046_does_not_open_existing_new_file(void)
{
    static char target[PATH_LENGTH];
    static char path[PATH_LENGTH];
    static struct stat status;
    const char *folder;
    int length;
    int file;

    WriteKeyFile(OldKey, KEY_FILE_LENGTH);
    folder = Bench_KeyFolder();
    length = snprintf(target, PATH_LENGTH, TARGET_FORMAT, folder);
    TEST_ASSERT_GREATER_THAN_INT(0, length);
    file = open(target, CREATE, OWNER_ONLY);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(0, file);
    TEST_ASSERT_EQUAL_INT(0, close(file));
    Bench_SetLinkAfterUnlink(target);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_WriteKey(KEY, NewKey));
    Bench_SetLinkAfterUnlink(NULL);
    TEST_ASSERT_EQUAL_INT(0, stat(target, &status));
    TEST_ASSERT_EQUAL_INT64(0, status.st_size);
    ExpectStoredKey(FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteKey(KEY, NewKey)); /* 残ったリンクは、次の保存が消す */
    ExpectStoredKey(TRUE);
    NewPath(path);
    TEST_ASSERT_EQUAL_INT(-1, lstat(path, &status));
    TEST_ASSERT_EQUAL_INT(0, unlink(target));
    explicit_bzero(target, PATH_LENGTH);
    explicit_bzero(path, PATH_LENGTH);
    status = NoStatus;
}

static void RunAll(void)
{
    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR013_no_folder_setting_is_an_error);
    RUN_TEST(SWR031_store_calls_in_order);
    RUN_TEST(SWR031_stop_at_every_step_leaves_one_valid_key);
    RUN_TEST(SWR031_failure_at_every_step_is_reported);
    RUN_TEST(SWR032_any_flipped_bit_is_detected);
    RUN_TEST(SWR032_missing_or_wrong_length_is_detected);
    RUN_TEST(SWR046_new_file_is_always_private);
    RUN_TEST(SWR046_does_not_open_existing_new_file);
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(KEY_FILE_LENGTH + 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, TOO_LONG);
    expected = (uint64_t)(KEY_FILE_LENGTH * 8U);
    TEST_ASSERT_EQUAL_UINT64(expected, FILE_BITS);
    expected = (uint64_t)(O_WRONLY | O_CREAT | O_TRUNC);
    TEST_ASSERT_EQUAL_UINT64(expected, CREATE);
}

int main(void)
{
    int failed;
    Std_ReturnType prepared;

    failed = EXIT_FAILURE;
    prepared = Bench_Prepare();
    if (prepared == E_OK)
    {
        RunAll();
        failed = UNITY_END();
    }
    else
    {
        (void)fputs(TEXT_NO_FOLDER, stderr); /* 終わりの番号でも分かる */
    }
    return failed;
}

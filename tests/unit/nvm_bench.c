/* nvm_bench.h の中身のうち、仮のフォルダと、ファイル・子プロセスの道具 */
#include "nvm_bench.h"

#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "nvm_calls.h"
#include "unity.h"

#define PATH_LENGTH (64U)
#define LAST_BIT_IN_BYTE (7U)
#define BYTE_SHIFT (3U) /* ビットの番号を、バイトの位置にする */
#define ANY_KEY (1U)
#define TEXT_VECU_NVM_DIR ("VECU_NVM_DIR")
#define FOLDER_FORM ("/tmp/nvm_XXXXXX")
#define KEY_FOLDER_FORM ("/tmp/key_XXXXXX")
#define NAME_FORMAT ("%s")
#define COUNTER_FORMAT ("%s/counter_ecu_x_%u.bin")
#define KEY_FORMAT ("%s/key_ecu_x_%u.bin")
#define OVERWRITE (1)
#define TEXT_VECU_KEY_DIR ("VECU_KEY_DIR")
#define ONE_BYTE (1U)
#define NOT_STOPPED (1)
#define NO_OPTIONS (0)
#define NEW_PROCESS (0) /* fork の結果：分けた、新しいほう */
#define NO_LETTERS (0)  /* snprintf の結果が、これより小さければ、失敗 */

static Std_ReturnType MakeFolder(char *path, const char *pattern);

const Bsw_EcuConfig Bsw_Ecu = {.name = "ecu_x", .messageCount = 1U};
const Bsw_MessageConfig Bsw_Messages[] = {{.name = "ONE", .dataId = BLOCK}};

static char Folder[PATH_LENGTH];
static char KeyFolder[PATH_LENGTH];
static char KeyPath[PATH_LENGTH];
static char CounterPath[PATH_LENGTH];

/* pattern の X を、ほかと重ならない文字にしたフォルダを作り、名前を path（PATH_LENGTH 文字）に入れる */
static Std_ReturnType MakeFolder(char *path, const char *pattern)
{
    Std_ReturnType result;
    const char *made;
    int length;

    TEST_ASSERT_NOT_NULL(path);
    TEST_ASSERT_NOT_NULL(pattern);
    result = E_NOT_OK;
    length = snprintf(path, PATH_LENGTH, NAME_FORMAT, pattern);
    made = mkdtemp(path);
    if (made == NULL)
    {
        /* 作れない */
    }
    else if (length < NO_LETTERS)
    {
        /* 名前を作れない */
    }
    else
    {
        result = E_OK;
    }
    return result;
}

Std_ReturnType Bench_Prepare(void)
{
    Std_ReturnType result;
    Std_ReturnType keyResult;
    int counterLength;
    int keyLength;

    result = MakeFolder(Folder, FOLDER_FORM);
    keyResult = MakeFolder(KeyFolder, KEY_FOLDER_FORM);
    counterLength = snprintf(CounterPath, PATH_LENGTH, COUNTER_FORMAT, Folder, BLOCK);
    keyLength = snprintf(KeyPath, PATH_LENGTH, KEY_FORMAT, KeyFolder, ANY_KEY);
    if (keyResult != E_OK)
    {
        result = E_NOT_OK;
    }
    else if (counterLength < NO_LETTERS)
    {
        result = E_NOT_OK;
    }
    else if (keyLength < NO_LETTERS)
    {
        result = E_NOT_OK;
    }
    else
    {
        /* カウンターのフォルダの結果のまま */
    }
    return result;
}

void Bench_Reset(void)
{
    Calls_Reset();
    TEST_ASSERT_EQUAL_INT(0, setenv(TEXT_VECU_NVM_DIR, Folder, OVERWRITE));
    TEST_ASSERT_EQUAL_INT(0, setenv(TEXT_VECU_KEY_DIR, KeyFolder, OVERWRITE));
    Serve_Reset();
}

const char *Bench_Folder(void)
{
    return Folder;
}

const char *Bench_KeyFolder(void)
{
    return KeyFolder;
}

const char *Bench_KeyPath(void)
{
    return KeyPath;
}

const char *Bench_CounterPath(void)
{
    return CounterPath;
}

void Bench_FlipBit(const char *path, uint32_t offset, uint32_t bit)
{
    static uint8_t value;
    ssize_t moved;
    off_t at;
    int file;

    TEST_ASSERT_NOT_NULL(path);
    at = (off_t)(offset + (bit >> BYTE_SHIFT));
    file = open(path, O_RDWR);
    moved = pread(file, &value, ONE_BYTE, at);
    TEST_ASSERT_EQUAL_INT64(1, moved);
    value ^= (uint8_t)(1U << (bit & LAST_BIT_IN_BYTE));
    moved = pwrite(file, &value, ONE_BYTE, at);
    TEST_ASSERT_EQUAL_INT64(1, moved);
    (void)close(file); /* 書けたかは、次に読む側で確かめる */
    value = 0U;
}

void Bench_StopInChild(void)
{
    static int status;
    pid_t child;
    pid_t ended;

    status = -1;
    child = fork();
    TEST_ASSERT_GREATER_OR_EQUAL_INT(NEW_PROCESS, child);
    if (child == NEW_PROCESS)
    {
        Arm();
        Bench_ActInChild(); /* 途中で止まるので、戻らない */
        _exit(NOT_STOPPED); /* 止まらずに終わった */
    }
    else
    {
        ended = waitpid(child, &status, NO_OPTIONS);
        TEST_ASSERT_EQUAL_INT(child, ended);
        TEST_ASSERT_EQUAL_INT(0, status);
    }
    status = 0;
}

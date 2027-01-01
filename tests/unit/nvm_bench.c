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
    length = snprintf(path, PATH_LENGTH, "%s", pattern);
    made = mkdtemp(path);
    if (made == NULL)
    {
        /* 作れない */
    }
    else if (length < 0)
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
    counterLength = snprintf(CounterPath, PATH_LENGTH, "%s/counter_ecu_x_%u.bin", Folder, BLOCK);
    keyLength = snprintf(KeyPath, PATH_LENGTH, "%s/key_ecu_x_%u.bin", KeyFolder, ANY_KEY);
    if (keyResult != E_OK)
    {
        result = E_NOT_OK;
    }
    else if (counterLength < 0)
    {
        result = E_NOT_OK;
    }
    else if (keyLength < 0)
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
    TEST_ASSERT_EQUAL_INT(0, setenv(TEXT_VECU_NVM_DIR, Folder, 1));
    TEST_ASSERT_EQUAL_INT(0, setenv("VECU_KEY_DIR", KeyFolder, 1));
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
    moved = pread(file, &value, 1U, at);
    TEST_ASSERT_EQUAL_INT64(1, moved);
    value ^= (uint8_t)(1U << (bit & LAST_BIT_IN_BYTE));
    moved = pwrite(file, &value, 1U, at);
    TEST_ASSERT_EQUAL_INT64(1, moved);
    (void)close(file); /* 書けたかは、次に読む側で確かめる */
}

void Bench_StopInChild(void)
{
    static int status;
    pid_t child;
    pid_t ended;

    status = -1;
    child = fork();
    TEST_ASSERT_TRUE(child >= 0);
    if (child == 0)
    {
        Arm();
        Bench_ActInChild(); /* 途中で止まるので、戻らない */
        _exit(1);           /* 止まらずに終わった */
    }
    else
    {
        ended = waitpid(child, &status, 0);
        TEST_ASSERT_EQUAL_INT(child, ended);
        TEST_ASSERT_EQUAL_INT(0, status);
    }
}

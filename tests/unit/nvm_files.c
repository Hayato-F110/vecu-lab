/* 差し替えた関数の側（nvm_calls.c）が使う、開いているものの名前と、割り込んで置くリンク */
#include <stddef.h>
#include <sys/stat.h>
#include <unistd.h>

#include "nvm_bench.h"
#include "nvm_calls.h"
#include "unity.h"

#define FOUND (0) /* stat の、調べられたときの値 */

static uint8_t IsSameFile(struct stat status, const char *path);

static const char *LinkTarget;

static const struct stat NoStatus = {.st_mode = 0U};

void Files_Reset(void)
{
    LinkTarget = NULL;
}

/* NULL なら置かないので、NULL を断らない */
void Bench_SetLinkAfterUnlink(const char *target)
{
    if (target != NULL)
    {
        LinkTarget = target;
    }
    else
    {
        LinkTarget = NULL;
    }
}

/* 頼まれていれば、消したばかりの名前に、リンクを置く */
void Files_PutLink(const char *path)
{
    TEST_ASSERT_NOT_NULL(path);
    if (LinkTarget != NULL)
    {
        TEST_ASSERT_EQUAL_INT(0, symlink(LinkTarget, path));
    }
    else
    {
        /* 頼まれていない */
    }
}

static uint8_t IsSameFile(struct stat status, const char *path)
{
    static struct stat other;
    uint8_t result;
    int found;

    TEST_ASSERT_NOT_NULL(path);
    found = stat(path, &other);
    if ((found == FOUND) && (other.st_ino == status.st_ino) && (other.st_dev == status.st_dev))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    other = NoStatus;
    return result;
}

uint8_t Files_IsFolder(struct stat status)
{
    uint8_t result;

    result = S_ISDIR(status.st_mode);
    return result;
}

/* 開いているものの名前：鍵のフォルダ・カウンターのフォルダ・ふつうのファイル */
const char *Files_Name(struct stat status)
{
    const char *name;
    const char *folder;
    const char *keyFolder;
    uint8_t isFolder;
    uint8_t isKeyFolder;
    uint8_t isCounterFolder;

    folder = Bench_Folder();
    keyFolder = Bench_KeyFolder();
    isFolder = Files_IsFolder(status);
    isKeyFolder = IsSameFile(status, keyFolder);
    isCounterFolder = IsSameFile(status, folder);
    if (isFolder == FALSE)
    {
        name = "ファイル";
    }
    else if (isKeyFolder == TRUE)
    {
        name = "鍵のフォルダ";
    }
    else if (isCounterFolder == TRUE)
    {
        name = "カウンターのフォルダ";
    }
    else
    {
        name = "ほかのフォルダ";
    }
    return name;
}

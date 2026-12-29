/* 差し替えた関数の側（nvm_calls.c）が使う、開いているものの名前と、割り込んで置くリンク */
#include <stddef.h>
#include <sys/stat.h>
#include <unistd.h>

#include "nvm_bench.h"
#include "nvm_calls.h"
#include "unity.h"

static const char *LinkTarget;

static bool IsSameFile(struct stat status, const char *path);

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

static bool IsSameFile(struct stat status, const char *path)
{
    static _Thread_local struct stat other;
    bool result;
    int found;

    TEST_ASSERT_NOT_NULL(path);
    found = stat(path, &other);
    result = (found == 0) && (other.st_ino == status.st_ino) && (other.st_dev == status.st_dev);
    return result;
}

bool Files_IsFolder(struct stat status)
{
    bool result;

    result = S_ISDIR(status.st_mode);
    return result;
}

/* 開いているものの名前：鍵のフォルダ・カウンターのフォルダ・ふつうのファイル */
const char *Files_Name(struct stat status)
{
    const char *name;
    const char *folder;
    const char *keyFolder;
    bool isFolder;
    bool isKeyFolder;
    bool isCounterFolder;

    folder = Bench_Folder();
    keyFolder = Bench_KeyFolder();
    isFolder = Files_IsFolder(status);
    isKeyFolder = IsSameFile(status, keyFolder);
    isCounterFolder = IsSameFile(status, folder);
    if (isFolder == false)
    {
        name = "ファイル";
    }
    else if (isKeyFolder == true)
    {
        name = "鍵のフォルダ";
    }
    else if (isCounterFolder == true)
    {
        name = "カウンターのフォルダ";
    }
    else
    {
        name = "ほかのフォルダ";
    }
    return name;
}

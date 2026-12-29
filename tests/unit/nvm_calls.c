/* ファイルを書く関数の差し替え（リンカーの --wrap）。nvm_bench.h の Arm から Bench_FolderSyncs までの中身。
 * 待たせる側は
 * nvm_waits.c。保存のスレッドから呼ばれるものの作業用の変数は、スレッドごとに持つ（_Thread_local） */
#include "nvm_calls.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "count.h"
#include "nvm_bench.h"
#include "unity.h"

#define CALLS_LENGTH (256U)

static bool Armed;
static uint32_t Step;
static uint32_t FailAt;
static uint32_t StopBefore;
static uint32_t StopAfter;
static bool HalfWrite;
static char Calls[CALLS_LENGTH];
static uint32_t FolderSyncs;
static bool FolderSyncFails;
static const char *LinkTarget;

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
int __real_unlink(const char *path);
int __wrap_unlink(const char *path);

static bool IsSameFile(struct stat status, const char *path);
static bool IsFolder(struct stat status);
static const char *Target(int file);
static void Record(const char *call, const char *target);
static bool FailsNow(void);
static bool FailsIfArmed(void);
static void StopIfAfter(void);
static const char *SlotName(uint64_t offset);
static bool FolderSyncResult(int file);
static void PutLink(const char *path);

void Calls_Reset(void)
{
    Armed = false;
    FailAt = NO_STEP;
    StopBefore = NO_STEP;
    StopAfter = NO_STEP;
    HalfWrite = false;
    FolderSyncs = 0U;
    FolderSyncFails = false;
    LinkTarget = NULL;
    Waits_Reset();
}

void Arm(void)
{
    Step = 0U;
    Calls[0] = '\0';
    Armed = true;
}

void Disarm(void)
{
    Armed = false;
}

void Bench_SetFailAt(uint32_t step)
{
    FailAt = step;
}

void Bench_SetStopBefore(uint32_t step)
{
    StopBefore = step;
}

void Bench_SetStopAfter(uint32_t step)
{
    StopAfter = step;
}

void Bench_SetHalfWrite(bool half)
{
    HalfWrite = half;
}

void Bench_SetFolderSyncFails(bool fails)
{
    FolderSyncFails = fails;
}

void Bench_SetLinkBeforeCreate(const char *target)
{
    LinkTarget = target;
}

const char *Bench_Calls(void)
{
    return Calls;
}

uint32_t Bench_FolderSyncs(void)
{
    return FolderSyncs;
}

/* ---- 差し替えた関数の道具 ---- */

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

static bool IsFolder(struct stat status)
{
    bool result;

    result = S_ISDIR(status.st_mode);
    return result;
}

/* 開いているものの名前：鍵のフォルダ・カウンターのフォルダ・ふつうのファイル */
static const char *Target(int file)
{
    static _Thread_local struct stat status;
    const char *name;
    const char *folder;
    const char *keyFolder;
    bool isFolder;
    bool isKeyFolder;
    bool isCounterFolder;

    TEST_ASSERT_EQUAL_INT(0, fstat(file, &status));
    folder = Bench_Folder();
    keyFolder = Bench_KeyFolder();
    isFolder = IsFolder(status);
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

static void Record(const char *call, const char *target)
{
    size_t used;
    size_t room;
    int written;

    TEST_ASSERT_NOT_NULL(call);
    TEST_ASSERT_NOT_NULL(target);
    used = strlen(Calls);
    room = CALLS_LENGTH - used;
    written = snprintf(&Calls[used], room, "%s:%s ", call, target);
    TEST_ASSERT_GREATER_THAN_INT(0, written);
    TEST_ASSERT_LESS_THAN_size_t(room, (size_t)written); /* 入りきらなければ、比べる前に落とす */
}

/* 呼び出しの前に呼ぶ。失敗させるなら true */
static bool FailsNow(void)
{
    bool result;

    Count_Up(&Step);
    if (Step == StopBefore)
    {
        _exit(0);
    }
    else
    {
        /* ここでは止めない */
    }
    result = (Step == FailAt);
    return result;
}

/* 数える間だけ数える。失敗させるなら true */
static bool FailsIfArmed(void)
{
    bool result;

    result = false;
    if (Armed == true)
    {
        result = FailsNow();
    }
    else
    {
        /* 数えない */
    }
    return result;
}

static void StopIfAfter(void)
{
    if (Step == StopAfter)
    {
        _exit(0);
    }
    else
    {
        /* ここでは止めない */
    }
}

/* 頼まれていれば、これから作るファイルの名前に、リンクを置く */
static void PutLink(const char *path)
{
    if (LinkTarget != NULL)
    {
        TEST_ASSERT_EQUAL_INT(0, symlink(LinkTarget, path));
    }
    else
    {
        /* 頼まれていない */
    }
}

/* ---- 差し替えた関数 ---- */

int __wrap_open(const char *path, int flags, ...)
{
    va_list arguments;
    unsigned int mode;
    uint32_t creates;
    const char *target;
    int file;
    bool fails;

    TEST_ASSERT_NOT_NULL(path);
    creates = (uint32_t)flags & (uint32_t)O_CREAT;
    va_start(arguments, flags);
    if (creates != 0U)
    {
        mode = va_arg(arguments, unsigned int);
        PutLink(path);
    }
    else
    {
        mode = 0U; /* 作らないときは、権限が渡されない */
    }
    va_end(arguments);
    fails = FailsIfArmed();
    if (fails == true)
    {
        errno = EACCES; /* 失敗させる。「ファイルがない」（ENOENT）とは違う理由にする */
        file = -1;
    }
    else if (Armed == true)
    {
        file = __real_open(path, flags, mode);
        target = Target(file);
        Record("open", target);
        StopIfAfter();
    }
    else
    {
        file = __real_open(path, flags, mode);
    }
    return file;
}

ssize_t __wrap_write(int file, const void *data, size_t length)
{
    ssize_t result;
    size_t half;
    bool fails;

    TEST_ASSERT_NOT_NULL(data);
    result = -1;
    half = length >> 1U;
    if (Armed == false)
    {
        result = __real_write(file, data, length);
    }
    else
    {
        fails = FailsNow();
        if (fails == true)
        {
            /* 失敗させる */
        }
        else if (HalfWrite == true)
        {
            (void)__real_write(file, data, half); /* 書けた長さは、読む側で確かめる */
            _exit(0);
        }
        else
        {
            const char *target;

            target = Target(file);
            Record("write", target);
            result = __real_write(file, data, length);
            StopIfAfter();
        }
    }
    return result;
}

/* 2つある欄の、どちらに書くか */
static const char *SlotName(uint64_t offset)
{
    const char *name;

    name = "1";
    if (offset == 0U)
    {
        name = "0";
    }
    else
    {
        /* 2つ目の欄 */
    }
    return name;
}

ssize_t __wrap_pwrite(int file, const void *data, size_t length, off_t offset)
{
    ssize_t result;
    size_t half;
    uint64_t position;
    bool fails;

    TEST_ASSERT_NOT_NULL(data);
    result = -1;
    half = length >> 1U;
    position = (uint64_t)offset;
    fails = FailsIfArmed();
    if (Armed == false)
    {
        Waits_HoldValue(data, length);
        result = __real_pwrite(file, data, length, offset);
    }
    else if (fails == true)
    {
        (void)__real_pwrite(file, data, half, offset); /* 途中まで書いて失敗した */
    }
    else if (HalfWrite == true)
    {
        (void)__real_pwrite(file, data, half, offset); /* 書けた長さは、読む側で確かめる */
        _exit(0);
    }
    else
    {
        const char *name;

        name = SlotName(position);
        Record("pwrite", name);
        result = __real_pwrite(file, data, length, offset);
        StopIfAfter();
    }
    return result;
}

/* フォルダの書き出しなら数える。戻り値は、成功したことにするか */
static bool FolderSyncResult(int file)
{
    static _Thread_local struct stat status;
    bool isFolder;
    bool isOk;

    isOk = true;
    TEST_ASSERT_EQUAL_INT(0, fstat(file, &status));
    isFolder = IsFolder(status);
    if (isFolder == true)
    {
        Count_Up(&FolderSyncs);
        isOk = (FolderSyncFails == false);
    }
    else
    {
        /* ふつうのファイル */
    }
    return isOk;
}

/* 本当には書き出さない（遅いだけで、テストの結果は変わらない） */
int __wrap_fsync(int file)
{
    int result;
    bool isOk;

    isOk = FolderSyncResult(file);
    if (Armed == true)
    {
        const char *target;
        bool fails;

        fails = FailsNow();
        isOk = isOk && (fails == false);
        target = Target(file);
        Record("fsync", target);
        StopIfAfter();
    }
    else
    {
        /* 数えない */
    }
    result = -1;
    if (isOk == true)
    {
        result = 0;
    }
    else
    {
        /* 失敗させる */
    }
    return result;
}

int __wrap_close(int file)
{
    int result;
    bool fails;

    if (Armed == true)
    {
        const char *target;

        fails = FailsNow();
        target = Target(file);
        Record("close", target);
        result = __real_close(file);
        if (fails == true)
        {
            result = -1;
        }
        else
        {
            /* 本当の結果を返す */
        }
        StopIfAfter();
    }
    else
    {
        result = __real_close(file);
    }
    return result;
}

int __wrap_rename(const char *from, const char *to)
{
    int result;
    bool fails;

    TEST_ASSERT_NOT_NULL(from);
    TEST_ASSERT_NOT_NULL(to);
    result = -1;
    if (Armed == false)
    {
        result = __real_rename(from, to);
    }
    else
    {
        fails = FailsNow();
        if (fails == false)
        {
            const char *keyPath;

            keyPath = Bench_KeyPath();
            TEST_ASSERT_EQUAL_STRING(keyPath, to);
            Record("rename", "鍵");
            result = __real_rename(from, to);
            StopIfAfter();
        }
        else
        {
            /* 失敗させる */
        }
    }
    return result;
}

/* 消すのは、残っていた仮のファイルだけ。なければ、本物と同じ失敗（ENOENT）を返す */
int __wrap_unlink(const char *path)
{
    int result;
    bool fails;

    TEST_ASSERT_NOT_NULL(path);
    result = -1;
    fails = FailsIfArmed();
    if (Armed == false)
    {
        result = __real_unlink(path);
    }
    else if (fails == false)
    {
        Record("unlink", "仮");
        result = __real_unlink(path);
        StopIfAfter();
    }
    else
    {
        errno = EACCES; /* 失敗させる。「ファイルがない」（ENOENT）とは違う理由にする */
    }
    return result;
}

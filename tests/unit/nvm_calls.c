/* ファイルを書く関数の差し替え（リンカーの --wrap）。nvm_bench.h の Arm から Bench_FolderSyncs までの中身。
 * 開いているものの名前とリンクは nvm_files.c、保存のプロセスの代役は nvm_serve.c */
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
#define CALL_FORMAT ("%s:%s ")
#define STOPPED (0) /* 途中で止まった子プロセスの、終わりの番号 */
#define NAME_KEY ("鍵")
#define NAME_TEMPORARY ("仮")
#define CALL_OPEN ("open")
#define CALL_WRITE ("write")
#define CALL_PWRITE ("pwrite")
#define CALL_FSYNC ("fsync")
#define CALL_CLOSE ("close")
#define CALL_RENAME ("rename")
#define CALL_UNLINK ("unlink")
#define FIRST_SLOT_AT (0U)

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

static const char *NameOf(int file);
static void Record(const char *call, const char *target);
static uint8_t FailsNow(void);
static uint8_t FailsIfArmed(void);
static void StopIfAfter(void);
static const char *SlotName(uint64_t offset);
static uint8_t FolderSyncResult(int file);

static uint8_t Armed;
static uint32_t StepCount;
static uint32_t FailAt;
static uint32_t StopBefore;
static uint32_t StopAfter;
static uint8_t HalfWrite;
static char Calls[CALLS_LENGTH];
static uint32_t FolderSyncs;
static uint8_t FolderSyncFails;

static const struct stat NoStatus = {.st_mode = 0U};

void Calls_Reset(void)
{
    Armed = FALSE;
    FailAt = NO_STEP;
    StopBefore = NO_STEP;
    StopAfter = NO_STEP;
    HalfWrite = FALSE;
    FolderSyncs = 0U;
    FolderSyncFails = FALSE;
    Files_Reset();
}

void Arm(void)
{
    StepCount = 0U;
    Calls[0] = '\0';
    Armed = TRUE;
}

void Disarm(void)
{
    Armed = FALSE;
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

void Bench_SetHalfWrite(uint8_t half)
{
    HalfWrite = half;
}

void Bench_SetFolderSyncFails(uint8_t fails)
{
    FolderSyncFails = fails;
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

static const char *NameOf(int file)
{
    static struct stat status;
    const char *name;

    TEST_ASSERT_EQUAL_INT(0, fstat(file, &status));
    name = Files_Name(status);
    status = NoStatus;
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
    written = snprintf(&Calls[used], room, CALL_FORMAT, call, target);
    TEST_ASSERT_GREATER_THAN_INT(0, written);
    TEST_ASSERT_LESS_THAN_size_t(room, (size_t)written); /* 入りきらなければ、比べる前に落とす */
}

/* 呼び出しの前に呼ぶ。失敗させるなら TRUE */
static uint8_t FailsNow(void)
{
    uint8_t result;

    Count_Up(&StepCount);
    if (StepCount == StopBefore)
    {
        _exit(STOPPED);
    }
    else
    {
        /* ここでは止めない */
    }
    if (StepCount == FailAt)
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

/* 数える間だけ数える。失敗させるなら TRUE */
static uint8_t FailsIfArmed(void)
{
    uint8_t result;

    result = FALSE;
    if (Armed == TRUE)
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
    if (StepCount == StopAfter)
    {
        _exit(STOPPED);
    }
    else
    {
        /* ここでは止めない */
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
    uint8_t fails;

    TEST_ASSERT_NOT_NULL(path);
    creates = (uint32_t)flags & (uint32_t)O_CREAT;
    va_start(arguments, flags);
    if (creates != NO_BITS)
    {
        mode = va_arg(arguments, unsigned int);
    }
    else
    {
        mode = 0U; /* 作らないときは、権限が渡されない */
    }
    va_end(arguments);
    fails = FailsIfArmed();
    if (fails == TRUE)
    {
        errno = EACCES; /* 失敗させる。「ファイルがない」（ENOENT）とは違う理由にする */
        file = -1;
    }
    else if (Armed == TRUE)
    {
        file = __real_open(path, flags, mode);
        target = NameOf(file);
        Record(CALL_OPEN, target);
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
    uint8_t fails;
    const char *target;

    TEST_ASSERT_NOT_NULL(data);
    result = -1;
    half = length >> 1U;
    if (Armed == FALSE)
    {
        result = __real_write(file, data, length);
    }
    else
    {
        fails = FailsNow();
        if (fails == TRUE)
        {
            /* 失敗させる */
        }
        else if (HalfWrite == TRUE)
        {
            (void)__real_write(file, data, half); /* 書けた長さは、読む側で確かめる */
            _exit(STOPPED);
        }
        else
        {
            target = NameOf(file);
            Record(CALL_WRITE, target);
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
    if (offset == FIRST_SLOT_AT)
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
    uint8_t fails;
    const char *name;

    TEST_ASSERT_NOT_NULL(data);
    result = -1;
    half = length >> 1U;
    position = (uint64_t)offset;
    fails = FailsIfArmed();
    if (Armed == FALSE)
    {
        result = __real_pwrite(file, data, length, offset);
    }
    else if (fails == TRUE)
    {
        (void)__real_pwrite(file, data, half, offset); /* 途中まで書いて失敗した */
    }
    else if (HalfWrite == TRUE)
    {
        (void)__real_pwrite(file, data, half, offset); /* 書けた長さは、読む側で確かめる */
        _exit(STOPPED);
    }
    else
    {
        name = SlotName(position);
        Record(CALL_PWRITE, name);
        result = __real_pwrite(file, data, length, offset);
        StopIfAfter();
    }
    return result;
}

/* フォルダの書き出しなら数える。戻り値は、成功したことにするか */
static uint8_t FolderSyncResult(int file)
{
    static struct stat status;
    uint8_t isFolder;
    uint8_t isOk;

    isOk = TRUE;
    TEST_ASSERT_EQUAL_INT(0, fstat(file, &status));
    isFolder = Files_IsFolder(status);
    if (isFolder == TRUE)
    {
        Count_Up(&FolderSyncs);
        if (FolderSyncFails == FALSE)
        {
            isOk = TRUE;
        }
        else
        {
            isOk = FALSE;
        }
    }
    else
    {
        /* ふつうのファイル */
    }
    status = NoStatus;
    return isOk;
}

/* 本当には書き出さない（遅いだけで、テストの結果は変わらない） */
int __wrap_fsync(int file)
{
    int result;
    uint8_t isOk;
    const char *target;
    uint8_t fails;

    isOk = FolderSyncResult(file);
    if (Armed == TRUE)
    {
        fails = FailsNow();
        if ((isOk == TRUE) && (fails == FALSE))
        {
            isOk = TRUE;
        }
        else
        {
            isOk = FALSE;
        }
        target = NameOf(file);
        Record(CALL_FSYNC, target);
        StopIfAfter();
    }
    else
    {
        /* 数えない */
    }
    result = -1;
    if (isOk == TRUE)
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
    uint8_t fails;
    const char *target;

    if (Armed == TRUE)
    {
        fails = FailsNow();
        target = NameOf(file);
        Record(CALL_CLOSE, target);
        result = __real_close(file);
        if (fails == TRUE)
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
    errno = ENOENT; /* 成功した関数も、errno を変えてよい。閉じたあとの値を頼る誤りを見つける */
    return result;
}

int __wrap_rename(const char *from, const char *to)
{
    int result;
    uint8_t fails;
    const char *keyPath;

    TEST_ASSERT_NOT_NULL(from);
    TEST_ASSERT_NOT_NULL(to);
    result = -1;
    if (Armed == FALSE)
    {
        result = __real_rename(from, to);
    }
    else
    {
        fails = FailsNow();
        if (fails == FALSE)
        {
            keyPath = Bench_KeyPath();
            TEST_ASSERT_EQUAL_STRING(keyPath, to);
            Record(CALL_RENAME, NAME_KEY);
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
    uint8_t fails;

    TEST_ASSERT_NOT_NULL(path);
    result = -1;
    fails = FailsIfArmed();
    if (Armed == FALSE)
    {
        result = __real_unlink(path);
    }
    else if (fails == FALSE)
    {
        Record(CALL_UNLINK, NAME_TEMPORARY);
        result = __real_unlink(path);
        StopIfAfter();
    }
    else
    {
        errno = EACCES; /* 失敗させる。「ファイルがない」（ENOENT）とは違う理由にする */
    }
    Files_PutLink(path);
    return result;
}

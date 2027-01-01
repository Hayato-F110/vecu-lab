/* 保存先を、ECU ごとに1人だけが使うための錠（SWR-048）。前の保存のプロセスが残っている間に起動すると、
 * 残っていた古い値が、新しい値を上書きする。すると、録っておいたフレームの再送が通る。
 * 錠は、分けたプロセスにも写り、全部が閉じるまで外れない。外す命令（LOCK_UN）は、全部で外れるので使わない */
#include "NvM.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>
#include <string.h>
#include <time.h> /* cppcheck-suppress misra-c2012-21.10 ; DEV-011 */

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM_Folder.h"
#include "NvM_Place.h"
#include "Posix.h"

#define OWNER_ONLY (0x180U)        /* ファイルの権限：持ち主だけが読み書きできる（8進数の 600） */
#define NAME_FORMAT ("%s/lock_%s") /* 保存先のフォルダと、ECU の名前 */
#define LONGEST_WAIT_MS (5000U)
#define RETRY_MS (10U)
#define NS_PER_MS (1000000)

static uint8_t MakePath(char *path);
static uint8_t IsPlainFile(int file);
static uint8_t OpenLock(const char *path);
static uint8_t TryLock(uint8_t *mustWait);
static uint8_t WaitForLock(void);
static uint8_t TakeLock(const char *path);

static int LockFile;
static uint8_t IsOpen; /* LockFile が、開いたファイルの番号か */

static uint8_t MakePath(char *path)
{
    const char *folder;
    int written;
    size_t length;
    uint8_t ok;

    folder = getenv(NVM_FOLDER); /* cppcheck-suppress misra-c2012-21.8 ; DEV-010 */
    ok = FALSE;
    if ((path != NULL) && (folder != NULL))
    {
        written = snprintf(path, NVM_PATH_LENGTH, NAME_FORMAT, folder, Bsw_Ecu.name);
        length = (size_t)written;
        if ((written > NO_BYTES) && (length < NVM_PATH_LENGTH))
        {
            ok = TRUE;
        }
        else
        {
            /* 長すぎる。途中で切れた名前を使わない */
        }
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
    }
    return ok;
}

/* フォルダでも、名前付きパイプでもない、ふつうのファイルか */
static uint8_t IsPlainFile(int file)
{
    static const struct stat noStatus = {0};
    static struct stat status;
    uint32_t kind;
    uint32_t plainKind;
    int error;
    uint8_t plain;

    error = fstat(file, &status);
    kind = (uint32_t)status.st_mode & (uint32_t)S_IFMT;
    plainKind = (uint32_t)S_IFREG;
    if ((error == POSIX_OK) && (kind == plainKind))
    {
        plain = TRUE;
    }
    else
    {
        plain = FALSE;
    }
    status = noStatus;
    return plain;
}

/* ふつうのファイルだけを開く。中身は読まず、書かない */
static uint8_t OpenLock(const char *path)
{
    uint32_t flags;
    uint8_t ok;

    ok = FALSE;
    LockFile = POSIX_FAILED;
    if (path != NULL)
    {
        /* リンクをたどらない。名前付きパイプの相手を待たない */
        flags = (uint32_t)O_RDONLY | (uint32_t)O_CREAT | (uint32_t)O_NOFOLLOW | (uint32_t)O_NONBLOCK |
                (uint32_t)O_CLOEXEC;
        LockFile = open(path, (int)flags, OWNER_ONLY);
    }
    else
    {
        /* 名前がない */
    }
    if (LockFile >= FIRST_FILE)
    {
        IsOpen = TRUE;
        ok = IsPlainFile(LockFile);
    }
    else
    {
        IsOpen = FALSE; /* リンクかフォルダか、作れない */
    }
    return ok;
}

/* 1回だけ試す。ほかが使っているか、合図で中断されたら、mustWait を TRUE にする */
static uint8_t TryLock(uint8_t *mustWait)
{
    uint32_t how;
    int locked;
    int error;
    uint8_t ok;

    ok = FALSE;
    if (mustWait != NULL)
    {
        *mustWait = FALSE;
        how = (uint32_t)LOCK_EX | (uint32_t)LOCK_NB; /* 1人だけが使う。空いていなくても、待たない */
        errno = 0;
        locked = flock(LockFile, (int)how);
        error = errno;
        if (locked == POSIX_OK)
        {
            ok = TRUE;
        }
        else if ((error == EWOULDBLOCK) || (error == EINTR))
        {
            *mustWait = TRUE;
        }
        else
        {
            /* 待っても取れない失敗 */
        }
    }
    else
    {
        /* 答えを書く所がない */
    }
    return ok;
}

static uint8_t WaitForLock(void)
{
    static const struct timespec pause = {.tv_sec = 0, .tv_nsec = (long)RETRY_MS * NS_PER_MS};
    static uint8_t mustWait;
    uint32_t waited;
    uint8_t ok;

    ok = TryLock(&mustWait);
    for (waited = 0U; waited < LONGEST_WAIT_MS; waited += RETRY_MS)
    {
        if (mustWait == FALSE)
        {
            break; /* 取れたか、待っても取れない失敗 */
        }
        else
        {
            (void)nanosleep(&pause, NULL); /* 早く起きても、試す回数が決まっている */
            ok = TryLock(&mustWait);
        }
    }
    mustWait = FALSE;
    return ok;
}

static uint8_t TakeLock(const char *path)
{
    uint8_t ok;

    ok = FALSE;
    if (path != NULL)
    {
        ok = OpenLock(path);
    }
    else
    {
        /* 名前がない */
    }
    if (ok == TRUE)
    {
        ok = WaitForLock();
    }
    else
    {
        /* 錠のファイルを開けない */
    }
    return ok;
}

Std_ReturnType NvM_Lock(void)
{
    static char path[NVM_PATH_LENGTH];
    Std_ReturnType result;
    uint8_t ok;

    result = E_NO_DATA; /* 保存先のフォルダを使えない */
    ok = MakePath(path);
    if (ok == TRUE)
    {
        ok = NvMPlace_CheckFolder(NVM_FOLDER, FALSE);
    }
    else
    {
        /* 名前を作れない */
    }
    if (ok == TRUE)
    {
        result = E_NOT_OK;
        ok = TakeLock(path);
    }
    else
    {
        /* 置き場所の間違い */
    }
    if (ok == TRUE)
    {
        result = E_OK;
    }
    else
    {
        NvM_Unlock(); /* 開いただけのファイルを残さない */
    }
    explicit_bzero(path, NVM_PATH_LENGTH);
    return result;
}

void NvM_Unlock(void)
{
    if (IsOpen == TRUE)
    {
        (void)close(LockFile); /* 何も書いていない */
        IsOpen = FALSE;
    }
    else
    {
        /* 取っていない */
    }
}

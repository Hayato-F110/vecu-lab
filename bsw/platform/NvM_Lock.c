/* 保存先を、ECU ごとに1人だけが使うための錠（SWR-048）。前の保存のプロセスが残っている間に起動すると、
 * 残っていた古い値が、新しい値を上書きする。すると、録っておいたフレームの再送が通る。
 * 錠は、分けたプロセスにも写り、全部が閉じるまで外れない。外す命令（LOCK_UN）は、全部で外れるので使わない */
#include "NvM.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>
#include <time.h> /* cppcheck-suppress misra-c2012-21.10 ; DEV-011 */

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM_Folder.h"
#include "NvM_Place.h"

#define OWNER_ONLY (0x180U) /* ファイルの権限：持ち主だけが読み書きできる（8進数の 600） */
/* リンクをたどらない。名前付きパイプの相手を待たない */
#define OPEN_LOCK (O_RDONLY | O_CREAT | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC)
#define LOCK_NOW (LOCK_EX | LOCK_NB) /* 1人だけが使う。空いていなくても、待たない */
#define LONGEST_WAIT_MS (5000U)
#define RETRY_MS (10U)
#define NS_PER_MS (1000000)

static int LockFile;
static uint8_t IsOpen; /* LockFile が、開いたファイルの番号か */

static uint8_t MakePath(char *path);
static uint8_t OpenLock(const char *path);
static uint8_t TryLock(uint8_t *mustWait);
static uint8_t WaitForLock(void);
static uint8_t TakeLock(const char *path);

static uint8_t MakePath(char *path)
{
    const char *folder;
    int written;
    uint8_t ok;

    folder = getenv(NVM_FOLDER); /* cppcheck-suppress misra-c2012-21.8 ; DEV-010 */
    ok = (path != NULL) && (folder != NULL);
    if (ok == TRUE)
    {
        written = snprintf(path, NVM_PATH_LENGTH, "%s/lock_%s", folder, Bsw_Ecu.name);
        ok = (written > 0) && ((size_t)written < NVM_PATH_LENGTH);
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
    }
    return ok;
}

/* ふつうのファイルだけを開く。中身は読まず、書かない */
static uint8_t OpenLock(const char *path)
{
    static struct stat status;
    int error;
    uint8_t ok;

    ok = (path != NULL);
    if (ok == TRUE)
    {
        LockFile = open(path, OPEN_LOCK, OWNER_ONLY);
        ok = (LockFile >= 0);
        IsOpen = ok;
    }
    else
    {
        /* 名前がない */
    }
    if (ok == TRUE)
    {
        error = fstat(LockFile, &status);
        ok = (error == 0) && S_ISREG(status.st_mode);
    }
    else
    {
        /* リンクかフォルダか、作れない */
    }
    return ok;
}

/* 1回だけ試す。ほかが使っているか、合図で中断されたら、mustWait を TRUE にする */
static uint8_t TryLock(uint8_t *mustWait)
{
    int locked;
    int error;
    uint8_t ok;

    ok = FALSE;
    if (mustWait != NULL)
    {
        errno = 0;
        locked = flock(LockFile, LOCK_NOW);
        error = errno;
        ok = (locked == 0);
        *mustWait = (!ok) && ((error == EWOULDBLOCK) || (error == EINTR));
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

/* 不揮発メモリーの真似が使う、ファイルの読み書き。途中で止まっても、前の値か新しい値のどちらかを残す。 */
#include "NvM_File.h"

#include <errno.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Posix.h"

#define NEW_FILE (".new") /* 書き終える前の、仮のファイルの名前の終わり */
#define ONE_BYTE (1U)
#define OWNER_ONLY (0x180U) /* ファイルの権限：持ち主だけが読み書きできる（8進数の 600） */

static uint8_t IsRegular(int file);
static Std_ReturnType ReasonOfOpen(void);
static Std_ReturnType KeepRegular(int file);
static Std_ReturnType OpenRegular(const char *path, uint32_t access);
static Std_ReturnType ReadAll(int file, uint8_t *data, size_t length);
static uint8_t RemoveLeftover(const char *path);
static uint8_t Finish(int file, uint8_t written);
static uint8_t WriteNew(const char *path, const uint8_t *record, size_t length);
static uint8_t WriteAll(const char *path, const uint8_t *record, size_t length);
static uint8_t Rename(const char *from, const char *to, const char *variable);
static uint8_t MakePaths(NvM_FileName name);

static const struct stat NoStatus = {0};

/* 開いたファイルの番号。保存のスレッドからも使うので、スレッドごとに持つ */
static _Thread_local int Opened; /* cppcheck-suppress misra-c2012-1.4 ; DEV-013 */
/* NvMFile_Replace が使う名前。呼ぶのは、保存のスレッドではなく本体だけ */
static char StoredPath[NVM_PATH_LENGTH];
static char NewPath[NVM_PATH_LENGTH];

static uint8_t IsRegular(int file)
{
    /* 保存のスレッドからも呼ばれるので、スレッドごとに持つ */
    static _Thread_local struct stat status; /* cppcheck-suppress misra-c2012-1.4 ; DEV-013 */
    uint32_t kind;
    int error;
    uint8_t regular;

    error = fstat(file, &status);
    kind = (uint32_t)status.st_mode & (uint32_t)S_IFMT;
    if ((error == POSIX_OK) && (kind == S_IFREG))
    {
        regular = TRUE;
    }
    else
    {
        regular = FALSE;
    }
    status = NoStatus;
    return regular;
}

/* open が失敗した理由。ファイルがなければ E_NO_DATA。
 * errno は、成功した関数も変えてよいので、open のすぐあとに呼ぶ */
static Std_ReturnType ReasonOfOpen(void)
{
    Std_ReturnType result;

    if (errno == ENOENT) /* cppcheck-suppress misra-c2012-22.10 ; DEV-012 */
    {
        result = E_NO_DATA;
    }
    else
    {
        /* リンクか、開けない */
        result = E_NOT_OK;
    }
    return result;
}

/* 開いたものがふつうのファイルなら E_OK。ほかは閉じて E_NOT_OK */
static Std_ReturnType KeepRegular(int file)
{
    Std_ReturnType result;
    uint8_t regular;

    regular = IsRegular(file);
    if (regular == TRUE)
    {
        result = E_OK; /* 呼ぶ側が閉じる */
    }
    else
    {
        (void)close(file); /* 何も書いていない。失敗しても、失うものはない */
        result = E_NOT_OK;
    }
    return result;
}

/* ふつうのファイルだけを開き、番号を Opened に入れる。リンク・名前付きパイプ・フォルダなどは開かない。
 * access は O_RDONLY か O_WRONLY。ファイルがなければ E_NO_DATA */
static Std_ReturnType OpenRegular(const char *path, uint32_t access)
{
    uint32_t flags;
    Std_ReturnType result;

    result = E_NOT_OK;
    if (path != NULL)
    {
        /* リンクをたどらない。名前付きパイプの相手を待たない（ふつうのファイルの読み書きは、変わらない） */
        flags = access | (uint32_t)O_NOFOLLOW | (uint32_t)O_NONBLOCK | (uint32_t)O_CLOEXEC;
        Opened = open(path, (int)flags);
        if (Opened >= FIRST_FILE)
        {
            result = KeepRegular(Opened);
        }
        else
        {
            result = ReasonOfOpen();
        }
    }
    else
    {
        /* 名前がない */
    }
    return result;
}

static Std_ReturnType ReadAll(int file, uint8_t *data, size_t length)
{
    static uint8_t extra;
    ssize_t size;
    ssize_t more;
    Std_ReturnType result;

    result = E_NOT_OK;
    if (data != NULL)
    {
        size = read(file, data, length);
        more = read(file, &extra, ONE_BYTE);
        if ((size == (ssize_t)length) && (more == NO_BYTES))
        {
            result = E_OK;
        }
        else
        {
            /* 長さが違う。途中までの値を使わない */
        }
    }
    else
    {
        /* 読む場所がない */
    }
    extra = 0U;
    return result;
}

/* ちょうど length バイトのファイルだけを受け入れる */
Std_ReturnType NvMFile_ReadExact(const char *path, uint8_t *data, size_t length)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if ((path != NULL) && (data != NULL))
    {
        result = OpenRegular(path, (uint32_t)O_RDONLY);
    }
    else
    {
        /* 読む場所がない */
    }
    if (result == E_OK)
    {
        result = ReadAll(Opened, data, length);
        (void)close(Opened); /* 読むために開いただけ。失敗しても、読めた値は正しい */
    }
    else
    {
        /* ファイルがないか、開けないか、ふつうのファイルではない */
    }
    return result;
}

/* 記憶装置まで書き込んで閉じる。written（全部書けたか）と合わせて、値が残ったと言えるときだけ TRUE */
static uint8_t Finish(int file, uint8_t written)
{
    int synced;
    int closed;
    uint8_t ok;

    synced = fsync(file);
    closed = close(file);
    if ((written == TRUE) && (synced == POSIX_OK) && (closed == POSIX_OK))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    return ok;
}

/* ふつうのファイルの一部に上書きし、記憶装置まで書き込む */
uint8_t NvMFile_Overwrite(const char *path, NvM_FilePart part)
{
    ssize_t size;
    Std_ReturnType result;
    uint8_t written;
    uint8_t ok;

    result = E_NOT_OK;
    written = FALSE;
    ok = FALSE;
    if ((path != NULL) && (part.data != NULL))
    {
        result = OpenRegular(path, (uint32_t)O_WRONLY);
    }
    else
    {
        /* 書くものがない */
    }
    if (result == E_OK)
    {
        size = pwrite(Opened, part.data, part.length, (off_t)part.at);
        if (size == (ssize_t)part.length)
        {
            written = TRUE;
        }
        else
        {
            /* 途中までしか書けない */
        }
        ok = Finish(Opened, written);
    }
    else
    {
        /* ファイルを開けないか、ふつうのファイルではない。書かずに失敗にする */
    }
    return ok;
}

/* 前の保存が途中で止まって残った、仮のファイルを消す。消さないと、次から新しく作れず、保存がずっと失敗する */
static uint8_t RemoveLeftover(const char *path)
{
    int removed;
    uint8_t ok;

    ok = FALSE;
    if (path != NULL)
    {
        errno = 0;
        removed = unlink(path); /* リンクなら、リンクだけを消す。フォルダは消さず、失敗になる */
        if ((removed == POSIX_OK) || (errno == ENOENT)) /* cppcheck-suppress misra-c2012-22.10 ; DEV-012 */
        {
            ok = TRUE;
        }
        else
        {
            /* 消せない */
        }
    }
    else
    {
        /* 名前がない */
    }
    return ok;
}

/* 新しいファイルを作って書き、記憶装置まで書き込む。
 * すでにあれば失敗にする。先に置かれたリンクの先へ書かず、ゆるい権限も引き継がない */
static uint8_t WriteNew(const char *path, const uint8_t *record, size_t length)
{
    uint32_t flags;
    int file;
    ssize_t size;
    uint8_t written;
    uint8_t ok;

    file = POSIX_FAILED;
    written = FALSE;
    ok = FALSE;
    flags = (uint32_t)O_WRONLY | (uint32_t)O_CREAT | (uint32_t)O_EXCL | (uint32_t)O_CLOEXEC;
    if ((path != NULL) && (record != NULL))
    {
        file = open(path, (int)flags, OWNER_ONLY);
    }
    else
    {
        /* 起きない。WriteAll が確かめた */
    }
    if (file >= FIRST_FILE)
    {
        size = write(file, record, length);
        if (size == (ssize_t)length)
        {
            written = TRUE;
        }
        else
        {
            /* 途中までしか書けない */
        }
        ok = Finish(file, written);
    }
    else
    {
        /* 仮のファイルを作れない。前のファイルは変えていない */
    }
    return ok;
}

/* 仮のファイルに書き、記憶装置まで書き込む */
static uint8_t WriteAll(const char *path, const uint8_t *record, size_t length)
{
    uint8_t ok;

    ok = FALSE;
    if ((path != NULL) && (record != NULL))
    {
        ok = RemoveLeftover(path);
    }
    else
    {
        /* 書くものがない */
    }
    if (ok == TRUE)
    {
        ok = WriteNew(path, record, length);
    }
    else
    {
        /* 残った仮のファイルを消せない */
    }
    return ok;
}

/* 名前を替え、フォルダも書き込む。フォルダを書き込むまでは、停電で名前の変更が消えることがある */
static uint8_t Rename(const char *from, const char *to, const char *variable)
{
    int renamed;
    uint8_t ok;

    ok = FALSE;
    renamed = POSIX_FAILED;
    if ((from != NULL) && (to != NULL) && (variable != NULL))
    {
        renamed = rename(from, to);
    }
    else
    {
        /* 名前がない */
    }
    if (renamed == POSIX_OK)
    {
        ok = NvMPlace_CheckFolder(variable, TRUE);
    }
    else
    {
        /* 名前を替えられない。前のファイルが残っている */
    }
    return ok;
}

/* 保存のファイルと、書き終える前の仮のファイルの名前を作る */
static uint8_t MakePaths(NvM_FileName name)
{
    uint8_t ok;

    ok = NvMPlace_MakePath(StoredPath, name, NVM_STORED);
    if (ok == TRUE)
    {
        ok = NvMPlace_MakePath(NewPath, name, NEW_FILE);
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    return ok;
}

/* 書き終えてから名前を替える。途中で止まっても、前の値か新しい値のどちらかが残る */
Std_ReturnType NvMFile_Replace(NvM_FileName name, const uint8_t *record, size_t length)
{
    Std_ReturnType result;
    uint8_t ok;

    result = E_NOT_OK;
    ok = MakePaths(name);
    if ((ok == TRUE) && (record != NULL))
    {
        ok = WriteAll(NewPath, record, length);
    }
    else
    {
        /* 名前を作れないか、書くものがない */
        ok = FALSE;
    }
    if (ok == TRUE)
    {
        ok = Rename(NewPath, StoredPath, name.variable);
    }
    else
    {
        /* 仮のファイルに書けない。前のファイルが残っている */
    }
    if (ok == TRUE)
    {
        result = E_OK;
    }
    else
    {
        /* 名前を替える前の失敗なら、前のファイルが残っている。フォルダを書き込めなかっただけなら、
         * もう新しいファイルに替わっていて、次の起動では新しい値になりうる */
    }
    return result;
}

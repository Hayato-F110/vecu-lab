/* 不揮発メモリーの真似が使う、ファイルの読み書き。途中で止まっても、前の値か新しい値のどちらかを残す。 */
#include "NvM_File.h"

#include <errno.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "Bsw_Cfg.h"

#define OWNER_ONLY (0x180U) /* ファイルの権限：持ち主だけが読み書きできる（8進数の 600） */

static bool SyncFolder(int folder, bool sync);
static bool IsRegular(int file);
static Std_ReturnType OpenResult(bool opened);
static Std_ReturnType OpenRegular(const char *path, uint32_t access, int *file);
static Std_ReturnType ReadAll(int file, uint8_t *data, size_t length);
static bool RemoveLeftover(const char *path);
static bool WriteAndClose(int file, const uint8_t *record, size_t length);
static bool WriteAll(const char *path, const uint8_t *record, size_t length);
static bool Rename(const char *from, const char *to, const char *variable);

/* 名前に ECU の名前を入れる。2つの ECU が同じ置き場所を使っても、互いの値を上書きしない */
bool NvMFile_MakePath(char *path, NvM_FileName name, const char *suffix)
{
    const char *directory;
    int written;
    bool ok;

    directory = getenv(name.variable); /* cppcheck-suppress misra-c2012-21.8 ; DEV-010 */
    ok = (path != NULL) && (suffix != NULL) && (directory != NULL);
    if (ok == true)
    {
        written = snprintf(path, NVM_PATH_LENGTH, "%s/%s_%s_%u%s", directory, name.kind, Bsw_Ecu.name,
                           name.id, suffix);
        ok = (written > 0) && ((size_t)written < NVM_PATH_LENGTH);
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
    }
    return ok;
}

/* sync なら、記憶装置まで書き込む */
static bool SyncFolder(int folder, bool sync)
{
    int synced;
    bool ok;

    synced = 0;
    if (sync == true)
    {
        synced = fsync(folder);
    }
    else
    {
        /* 開けるかだけを見る */
    }
    ok = (synced == 0);
    return ok;
}

/* 置き場所のフォルダを開く。sync なら、名前の変更を記憶装置まで書き込む */
bool NvMFile_CheckFolder(const char *variable, bool sync)
{
    const char *directory;
    uint32_t flags;
    int folder;
    bool ok;

    directory = NULL;
    folder = -1;
    if (variable != NULL)
    {
        directory = getenv(variable); /* cppcheck-suppress misra-c2012-21.8 ; DEV-010 */
    }
    else
    {
        /* 環境変数の名前がない */
    }
    if (directory != NULL)
    {
        flags = (uint32_t)O_RDONLY | (uint32_t)O_DIRECTORY | (uint32_t)O_CLOEXEC;
        folder = open(directory, (int)flags);
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
    }
    ok = (folder >= 0);
    if (ok == true)
    {
        ok = SyncFolder(folder, sync);
        (void)close(folder); /* 読むために開いただけ。失敗しても、書いた値は変わらない */
    }
    else
    {
        /* フォルダを開けない */
    }
    return ok;
}

static bool IsRegular(int file)
{
    /* 保存のスレッドからも呼ばれるので、スレッドごとに持つ */
    static _Thread_local struct stat status; /* cppcheck-suppress misra-c2012-1.4 ; DEV-013 */
    int error;
    bool regular;

    error = fstat(file, &status);
    regular = (error == 0) && S_ISREG(status.st_mode);
    return regular;
}

/* open の結果。ファイルがなければ E_NO_DATA。
 * errno は、成功した関数も変えてよいので、open のすぐあとに呼ぶ */
static Std_ReturnType OpenResult(bool opened)
{
    Std_ReturnType result;

    result = E_NOT_OK; /* リンクか、開けない */
    if (opened == true)
    {
        result = E_OK;
    }
    else if (errno == ENOENT) /* cppcheck-suppress misra-c2012-22.10 ; DEV-012 */
    {
        result = E_NO_DATA;
    }
    else
    {
        /* 上で入れた値のまま */
    }
    return result;
}

/* ふつうのファイルだけを開き、番号を file に書く。リンク・名前付きパイプ・フォルダなどは開かない。
 * access は O_RDONLY か O_WRONLY。ファイルがなければ E_NO_DATA */
static Std_ReturnType OpenRegular(const char *path, uint32_t access, int *file)
{
    uint32_t flags;
    Std_ReturnType result;
    bool ok;

    result = E_NOT_OK;
    ok = (path != NULL) && (file != NULL);
    if (ok == true)
    {
        /* リンクをたどらない。名前付きパイプの相手を待たない（ふつうのファイルの読み書きは、変わらない） */
        flags = access | (uint32_t)O_NOFOLLOW | (uint32_t)O_NONBLOCK | (uint32_t)O_CLOEXEC;
        *file = open(path, (int)flags);
        ok = (*file >= 0);
        result = OpenResult(ok);
    }
    else
    {
        /* 名前か、番号を書く所がない */
    }
    if (ok == true)
    {
        ok = IsRegular(*file);
        if (ok == false)
        {
            (void)close(*file); /* 何も書いていない。失敗しても、失うものはない */
            result = E_NOT_OK;
        }
        else
        {
            /* 呼ぶ側が閉じる */
        }
    }
    else
    {
        /* 開けなかった */
    }
    return result;
}

static Std_ReturnType ReadAll(int file, uint8_t *data, size_t length)
{
    static uint8_t extra;
    ssize_t size;
    ssize_t more;
    bool ok;
    Std_ReturnType result;

    result = E_NOT_OK;
    ok = false;
    if (data != NULL)
    {
        size = read(file, data, length);
        more = read(file, &extra, 1U);
        ok = (size == (ssize_t)length) && (more == 0);
    }
    else
    {
        /* 読む場所がない */
    }
    if (ok == true)
    {
        result = E_OK;
    }
    else
    {
        /* 長さが違う。途中までの値を使わない */
    }
    return result;
}

/* ちょうど length バイトのファイルだけを受け入れる */
Std_ReturnType NvMFile_ReadExact(const char *path, uint8_t *data, size_t length)
{
    static int file;
    Std_ReturnType result;
    bool ok;

    result = E_NOT_OK;
    ok = (path != NULL) && (data != NULL);
    if (ok == true)
    {
        result = OpenRegular(path, (uint32_t)O_RDONLY, &file);
    }
    else
    {
        /* 読む場所がない */
    }
    if (result == E_OK)
    {
        result = ReadAll(file, data, length);
        (void)close(file); /* 読むために開いただけ。失敗しても、読めた値は正しい */
    }
    else
    {
        /* ファイルがないか、開けないか、ふつうのファイルではない */
    }
    return result;
}

/* ふつうのファイルの一部に上書きし、記憶装置まで書き込む */
bool NvMFile_Overwrite(const char *path, NvM_FilePart part)
{
    static _Thread_local int file; /* cppcheck-suppress misra-c2012-1.4 ; DEV-013 */
    ssize_t size;
    int flushed;
    int closed;
    Std_ReturnType opened;
    bool ok;

    ok = (path != NULL) && (part.data != NULL);
    if (ok == true)
    {
        opened = OpenRegular(path, (uint32_t)O_WRONLY, &file);
        ok = (opened == E_OK);
    }
    else
    {
        /* 書くものがない */
    }
    if (ok == true)
    {
        size = pwrite(file, part.data, part.length, (off_t)part.at);
        flushed = fsync(file);
        closed = close(file);
        ok = (size == (ssize_t)part.length) && (flushed == 0) && (closed == 0);
    }
    else
    {
        /* ファイルを開けないか、ふつうのファイルではない。書かずに失敗にする */
    }
    return ok;
}

/* 前の保存が途中で止まって残った、仮のファイルを消す。消さないと、次から新しく作れず、保存がずっと失敗する */
static bool RemoveLeftover(const char *path)
{
    int removed;
    bool ok;

    ok = false;
    if (path != NULL)
    {
        errno = 0;
        removed = unlink(path); /* リンクなら、リンクだけを消す。フォルダは消さず、失敗になる */
        ok = (removed == 0) || (errno == ENOENT); /* cppcheck-suppress misra-c2012-22.10 ; DEV-012 */
    }
    else
    {
        /* 名前がない */
    }
    return ok;
}

/* 開いたファイルに書き、記憶装置まで書き込んで閉じる。書けなくても閉じる */
static bool WriteAndClose(int file, const uint8_t *record, size_t length)
{
    ssize_t size;
    int synced;
    int closed;
    bool ok;

    size = -1;
    if (record != NULL)
    {
        size = write(file, record, length);
    }
    else
    {
        /* 書くものがない */
    }
    synced = fsync(file);
    closed = close(file);
    ok = (size == (ssize_t)length) && (synced == 0) && (closed == 0);
    return ok;
}

/* 仮のファイルを新しく作り、記憶装置まで書き込む */
static bool WriteAll(const char *path, const uint8_t *record, size_t length)
{
    uint32_t flags;
    int file;
    bool ok;

    ok = (path != NULL) && (record != NULL);
    if (ok == true)
    {
        ok = RemoveLeftover(path);
    }
    else
    {
        /* 書くものがない */
    }
    if (ok == true)
    {
        /* すでにあれば失敗にする。先に置かれたリンクの先へ書かず、ゆるい権限も引き継がない */
        flags = (uint32_t)O_WRONLY | (uint32_t)O_CREAT | (uint32_t)O_EXCL | (uint32_t)O_CLOEXEC;
        file = open(path, (int)flags, OWNER_ONLY);
        ok = (file >= 0);
    }
    else
    {
        /* 残った仮のファイルを消せない */
    }
    if (ok == true)
    {
        ok = WriteAndClose(file, record, length);
    }
    else
    {
        /* 仮のファイルを作れない。前のファイルは変えていない */
    }
    return ok;
}

/* 名前を替え、フォルダも書き込む。フォルダを書き込むまでは、停電で名前の変更が消えることがある */
static bool Rename(const char *from, const char *to, const char *variable)
{
    int renamed;
    bool ok;

    ok = (from != NULL) && (to != NULL) && (variable != NULL);
    if (ok == true)
    {
        renamed = rename(from, to);
        ok = (renamed == 0);
    }
    else
    {
        /* 名前がない */
    }
    if (ok == true)
    {
        ok = NvMFile_CheckFolder(variable, true);
    }
    else
    {
        /* 名前を替えられない。前のファイルが残っている */
    }
    return ok;
}

/* 書き終えてから名前を替える。途中で止まっても、前の値か新しい値のどちらかが残る */
Std_ReturnType NvMFile_Replace(NvM_FileName name, const uint8_t *record, size_t length)
{
    static char path[NVM_PATH_LENGTH];
    static char temporary[NVM_PATH_LENGTH];
    Std_ReturnType result;
    bool isMade;
    bool ok;

    result = E_NOT_OK;
    isMade = NvMFile_MakePath(path, name, NVM_STORED);
    ok = NvMFile_MakePath(temporary, name, ".new");
    ok = ok && isMade && (record != NULL);
    if (ok == true)
    {
        ok = WriteAll(temporary, record, length);
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    if (ok == true)
    {
        ok = Rename(temporary, path, name.variable);
    }
    else
    {
        /* 仮のファイルに書けない。前のファイルが残っている */
    }
    if (ok == true)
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

/* 不揮発メモリーの真似が使う、ファイルの読み書き。途中で止まっても、前の値か新しい値のどちらかを残す。
 * 標準入出力を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」） */
#include "NvM_File.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define OWNER_ONLY (0600) /* ファイルの権限：持ち主だけが読み書きできる */

static bool WriteAll(const char *path, const uint8_t *record, size_t length);

/* 名前に ECU の名前を入れる。2つの ECU が同じ置き場所を使っても、互いの値を上書きしない */
bool NvMFile_MakePath(char *path, NvM_FileName name, const char *suffix)
{
    const char *directory;
    int written;

    directory = getenv(name.variable);
    written = -1;
    if ((path != NULL) && (suffix != NULL) && (directory != NULL))
    {
        written = snprintf(path, NVM_PATH_LENGTH, "%s/%s_%s_%u%s", directory, name.kind, Bsw_Ecu.name,
                           name.id, suffix);
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
    }
    return (written > 0) && ((size_t)written < NVM_PATH_LENGTH);
}

/* 置き場所のフォルダを開く。sync なら、名前の変更を記憶装置まで書き込む */
bool NvMFile_CheckFolder(const char *variable, bool sync)
{
    const char *directory;
    bool ok;

    directory = (variable != NULL) ? getenv(variable) : NULL;
    ok = false;
    if (directory != NULL)
    {
        int folder;

        folder = open(directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if (folder >= 0)
        {
            ok = (!sync) || (fsync(folder) == 0);
            (void)close(folder); /* 読むために開いただけ。失敗しても、書いた値は変わらない */
        }
        else
        {
            /* フォルダを開けない */
        }
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
    }
    return ok;
}

/* ちょうど length バイトのファイルだけを受け入れる */
Std_ReturnType NvMFile_ReadExact(const char *path, uint8_t *data, size_t length)
{
    Std_ReturnType result;
    int file;

    result = E_NOT_OK;
    errno = 0;
    file = ((path != NULL) && (data != NULL)) ? open(path, O_RDONLY | O_CLOEXEC) : -1;
    if (file < 0)
    {
        result = (errno == ENOENT) ? E_NO_DATA : E_NOT_OK;
    }
    else
    {
        static uint8_t extra;

        if ((read(file, data, length) == (ssize_t)length) && (read(file, &extra, 1U) == 0))
        {
            result = E_OK;
        }
        else
        {
            /* 長さが違う。途中までの値を使わない */
        }
        (void)close(file); /* 読むために開いただけ。失敗しても、読めた値は正しい */
    }
    return result;
}

/* 仮のファイルに書き、記憶装置まで書き込む */
static bool WriteAll(const char *path, const uint8_t *record, size_t length)
{
    int file;
    bool ok;

    ok = false;
    file = ((path != NULL) && (record != NULL))
               ? open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, OWNER_ONLY)
               : -1;
    if (file >= 0)
    {
        ok = (write(file, record, length) == (ssize_t)length) && (fsync(file) == 0);
        ok = (close(file) == 0) && ok;
    }
    else
    {
        /* 仮のファイルを作れない。前のファイルは変えていない */
    }
    return ok;
}

/* 書き終えてから名前を替える。途中で止まっても、前の値か新しい値のどちらかが残る */
Std_ReturnType NvMFile_Replace(NvM_FileName name, const uint8_t *record, size_t length)
{
    static char path[NVM_PATH_LENGTH];
    static char temporary[NVM_PATH_LENGTH];
    Std_ReturnType result;

    result = E_NOT_OK;
    if ((record != NULL) && NvMFile_MakePath(path, name, NVM_STORED) &&
        NvMFile_MakePath(temporary, name, ".new"))
    {
        /* フォルダも書き込むまでは、停電で名前の変更が消えることがある */
        if (WriteAll(temporary, record, length) && (rename(temporary, path) == 0) &&
            NvMFile_CheckFolder(name.variable, true))
        {
            result = E_OK;
        }
        else
        {
            /* 名前を替える前の失敗なら、前のファイルが残っている。フォルダを書き込めなかっただけなら、
             * もう新しいファイルに替わっていて、次の起動では新しい値になりうる */
        }
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    return result;
}

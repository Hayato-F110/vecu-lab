/* 不揮発メモリーの真似が使う、ファイルの名前と置き場所。ファイルの読み書きは NvM_File.c */
#include "NvM_Place.h"

#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>

#include <fcntl.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "Posix.h"

#define PATH_FORMAT ("%s/%s_%s_%u%s")

static uint8_t SyncFolder(int folder, uint8_t sync);

/* 名前に ECU の名前を入れる。2つの ECU が同じ置き場所を使っても、互いの値を上書きしない */
uint8_t NvMPlace_MakePath(char *path, NvM_FileName name, const char *suffix)
{
    const char *directory;
    int written;
    uint8_t ok;

    ok = FALSE;
    directory = getenv(name.variable); /* cppcheck-suppress misra-c2012-21.8 ; DEV-010 */
    if ((path != NULL) && (suffix != NULL) && (directory != NULL))
    {
        written =
            snprintf(path, NVM_PATH_LENGTH, PATH_FORMAT, directory, name.kind, Bsw_Ecu.name, name.id, suffix);
        if ((written > NO_BYTES) && ((size_t)written < NVM_PATH_LENGTH))
        {
            ok = TRUE;
        }
        else
        {
            /* 長すぎる。切れた名前を使わない */
        }
    }
    else
    {
        /* 環境変数がない。場所を推測せず、失敗にする */
    }
    return ok;
}

/* sync なら、記憶装置まで書き込む */
static uint8_t SyncFolder(int folder, uint8_t sync)
{
    int synced;
    uint8_t ok;

    synced = POSIX_OK;
    if (sync == TRUE)
    {
        synced = fsync(folder);
    }
    else
    {
        /* 開けるかだけを見る */
    }
    if (synced == POSIX_OK)
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    return ok;
}

/* 置き場所のフォルダを開く。sync なら、名前の変更を記憶装置まで書き込む */
uint8_t NvMPlace_CheckFolder(const char *variable, uint8_t sync)
{
    const char *directory;
    uint32_t flags;
    int folder;
    uint8_t ok;

    directory = NULL;
    folder = POSIX_FAILED;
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
    if (folder >= FIRST_FILE)
    {
        ok = SyncFolder(folder, sync);
        (void)close(folder); /* 読むために開いただけ。失敗しても、書いた値は変わらない */
    }
    else
    {
        /* フォルダを開けない */
        ok = FALSE;
    }
    return ok;
}

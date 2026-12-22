/* 不揮発メモリーの真似（PC の上のファイル）。置き場所は環境変数 VECU_NVM_DIR・VECU_KEY_DIR。
 * 標準入出力を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」）。 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "Bsw.h"

#define PATH_LENGTH (512U)
#define KIND_LENGTH (64U)
#define RECORD_LENGTH (16U) /* 値 8 バイトと、その反転 8 バイト（壊れたことに気づくため） */

static bool MakePath(char *path, const char *variable, const char *kind, unsigned int id, const char *suffix)
{
    const char *const directory = getenv(variable);
    int written = -1;

    if (directory != NULL)
    {
        written = snprintf(path, PATH_LENGTH, "%s/%s_%u%s", directory, kind, id, suffix);
    }
    return (written > 0) && ((size_t)written < PATH_LENGTH);
}

/* 名前に ECU の名前を入れる。2つの ECU が同じ置き場所を使っても、互いの値を上書きしない */
static bool MakeCounterPath(char *path, unsigned int id, const char *suffix)
{
    char kind[KIND_LENGTH];
    const int written = snprintf(kind, sizeof(kind), "counter_%s", Bsw_EcuName);

    return (written > 0) && ((size_t)written < sizeof(kind)) &&
           MakePath(path, "VECU_NVM_DIR", kind, id, suffix);
}

/* 置き場所のフォルダを開く。sync なら、名前の変更を記憶装置まで書き込む */
static bool CheckFolder(bool sync)
{
    const char *const directory = getenv("VECU_NVM_DIR");
    bool ok = false;

    if (directory != NULL)
    {
        const int folder = open(directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC);

        if (folder >= 0)
        {
            ok = (!sync) || (fsync(folder) == 0);
            (void)close(folder);
        }
    }
    return ok;
}

/* ちょうど length バイトのファイルだけを受け入れる */
static Std_ReturnType ReadExact(const char *path, uint8_t *data, size_t length)
{
    Std_ReturnType result = E_NOT_OK;
    const int file = open(path, O_RDONLY | O_CLOEXEC);

    if (file < 0)
    {
        result = (errno == ENOENT) ? E_NO_DATA : E_NOT_OK;
    }
    else
    {
        uint8_t extra;

        if ((read(file, data, length) == (ssize_t)length) && (read(file, &extra, 1U) == 0))
        {
            result = E_OK;
        }
        (void)close(file);
    }
    return result;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    char path[PATH_LENGTH];
    uint8_t record[RECORD_LENGTH];
    Std_ReturnType result = E_NOT_OK;

    if (MakeCounterPath(path, blockId, ".bin"))
    {
        result = ReadExact(path, record, sizeof(record));
        if (result == E_OK)
        {
            uint64_t inverted;

            (void)memcpy(value, &record[0], sizeof(*value));
            (void)memcpy(&inverted, &record[8], sizeof(inverted));
            result = (*value == ~inverted) ? E_OK : E_NOT_OK;
        }
        else if ((result == E_NO_DATA) && (!CheckFolder(false)))
        {
            /* フォルダごとないのは、工場出荷の状態ではなく、置き場所の間違い */
            result = E_NOT_OK;
        }
        else
        {
            /* ファイルだけがない（工場出荷の状態）か、読めない */
        }
    }
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    char path[PATH_LENGTH];
    char temporary[PATH_LENGTH];
    Std_ReturnType result = E_NOT_OK;

    if (MakeCounterPath(path, blockId, ".bin") && MakeCounterPath(temporary, blockId, ".new"))
    {
        const int file = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);

        if (file >= 0)
        {
            uint8_t record[RECORD_LENGTH];
            const uint64_t inverted = ~value;
            bool ok;

            (void)memcpy(&record[0], &value, sizeof(value));
            (void)memcpy(&record[8], &inverted, sizeof(inverted));
            ok = (write(file, record, sizeof(record)) == (ssize_t)sizeof(record)) && (fsync(file) == 0);
            ok = (close(file) == 0) && ok;
            /* 書き終えてから名前を替える。途中で止まっても、前の値か新しい値のどちらかが残る */
            /* フォルダも書き込むまでは、停電で名前の変更が消えることがある */
            if (ok && (rename(temporary, path) == 0) && CheckFolder(true))
            {
                result = E_OK;
            }
        }
    }
    return result;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    char path[PATH_LENGTH];
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, "VECU_KEY_DIR", "key", keyId, ".bin") &&
        (ReadExact(path, key, CSM_KEY_LENGTH) == E_OK))
    {
        result = E_OK;
    }
    return result;
}

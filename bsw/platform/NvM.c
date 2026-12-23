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
#define NVM_FOLDER "VECU_NVM_DIR"
#define KEY_FOLDER "VECU_KEY_DIR"
#define RECORD_LENGTH (16U) /* 値 8 バイトと、その反転 8 バイト（壊れたことに気づくため） */
#define KEY_RECORD_LENGTH (CSM_KEY_LENGTH * 2U) /* 鍵 16 バイトと、その反転 16 バイト */

/* 名前に ECU の名前を入れる。2つの ECU が同じ置き場所を使っても、互いの値を上書きしない */
static bool MakePath(char *path, const char *variable, const char *kind, unsigned int id, const char *suffix)
{
    const char *const directory = getenv(variable);
    int written = -1;

    if (directory != NULL)
    {
        written = snprintf(path, PATH_LENGTH, "%s/%s_%s_%u%s", directory, kind, Bsw_EcuName, id, suffix);
    }
    return (written > 0) && ((size_t)written < PATH_LENGTH);
}

/* 置き場所のフォルダを開く。sync なら、名前の変更を記憶装置まで書き込む */
static bool CheckFolder(const char *variable, bool sync)
{
    const char *const directory = getenv(variable);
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

/* 書き終えてから名前を替える。途中で止まっても、前の値か新しい値のどちらかが残る */
static Std_ReturnType Replace(const char *variable, const char *kind, unsigned int id, const uint8_t *record,
                              size_t length)
{
    char path[PATH_LENGTH];
    char temporary[PATH_LENGTH];
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, variable, kind, id, ".bin") && MakePath(temporary, variable, kind, id, ".new"))
    {
        const int file = open(temporary, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);

        if (file >= 0)
        {
            bool ok = (write(file, record, length) == (ssize_t)length) && (fsync(file) == 0);

            ok = (close(file) == 0) && ok;
            /* フォルダも書き込むまでは、停電で名前の変更が消えることがある */
            if (ok && (rename(temporary, path) == 0) && CheckFolder(variable, true))
            {
                result = E_OK;
            }
        }
    }
    return result;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    char path[PATH_LENGTH];
    uint8_t record[RECORD_LENGTH];
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, NVM_FOLDER, "counter", blockId, ".bin"))
    {
        result = ReadExact(path, record, sizeof(record));
        if (result == E_OK)
        {
            uint64_t inverted;

            (void)memcpy(value, &record[0], sizeof(*value));
            (void)memcpy(&inverted, &record[8], sizeof(inverted));
            result = (*value == ~inverted) ? E_OK : E_NOT_OK;
        }
        else if ((result == E_NO_DATA) && (!CheckFolder(NVM_FOLDER, false)))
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
    uint8_t record[RECORD_LENGTH];
    const uint64_t inverted = ~value;

    (void)memcpy(&record[0], &value, sizeof(value));
    (void)memcpy(&record[8], &inverted, sizeof(inverted));
    return Replace(NVM_FOLDER, "counter", blockId, record, sizeof(record));
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    char path[PATH_LENGTH];
    uint8_t record[KEY_RECORD_LENGTH] = {0};
    Std_ReturnType result = E_NOT_OK;

    if (MakePath(path, KEY_FOLDER, "key", keyId, ".bin") && (ReadExact(path, record, sizeof(record)) == E_OK))
    {
        uint8_t wrong = 0U;

        for (size_t i = 0U; i < CSM_KEY_LENGTH; i++)
        {
            wrong |= (uint8_t)(record[i] ^ record[CSM_KEY_LENGTH + i] ^ 0xFFU);
        }
        if (wrong == 0U)
        {
            (void)memcpy(key, record, CSM_KEY_LENGTH);
            result = E_OK;
        }
    }
    explicit_bzero(record, sizeof(record));
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    uint8_t record[KEY_RECORD_LENGTH];
    Std_ReturnType result;

    for (size_t i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        record[i] = key[i];
        record[CSM_KEY_LENGTH + i] = (uint8_t)(key[i] ^ 0xFFU);
    }
    result = Replace(KEY_FOLDER, "key", keyId, record, sizeof(record));
    explicit_bzero(record, sizeof(record));
    return result;
}

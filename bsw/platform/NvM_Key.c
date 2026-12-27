/* 不揮発メモリーの真似のうち、鍵の読み書き。カウンターは NvM.c、ファイルの読み書きは NvM_File.c。
 * 標準入出力を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」） */
#include "NvM.h"

#include <stddef.h>
#include <string.h>

#include "Csm_Types.h"
#include "NvM_File.h"
#include "NvM_Folder.h"

#define KEY_RECORD_LENGTH (CSM_KEY_LENGTH * 2U) /* 鍵 16 バイトと、その反転 16 バイト */

static NvM_FileName KeyFile(uint8_t keyId);

/* 読む側と書く側で、名前の部品を1か所にそろえる */
static NvM_FileName KeyFile(uint8_t keyId)
{
    NvM_FileName name;

    name.variable = NVM_KEY_FOLDER;
    name.kind = "key";
    name.id = keyId;
    return name;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    size_t i;
    NvM_FileName name;
    static char path[NVM_PATH_LENGTH];
    static uint8_t record[KEY_RECORD_LENGTH]; /* 鍵が入る。使い終わったら、すぐ消す */
    uint8_t wrong;
    bool ok;
    Std_ReturnType result;

    name = KeyFile(keyId);
    result = E_NOT_OK;
    ok = NvMFile_MakePath(path, name, NVM_STORED);
    if (ok == true)
    {
        result = NvMFile_ReadExact(path, record, KEY_RECORD_LENGTH);
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    wrong = 0U;
    for (i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        wrong |= (uint8_t)(record[i] ^ record[CSM_KEY_LENGTH + i] ^ BYTE_MASK);
    }
    ok = (key != NULL) && (result == E_OK) && (wrong == 0U);
    result = E_NOT_OK;
    if (ok == true)
    {
        (void)memcpy(key, record, CSM_KEY_LENGTH);
        result = E_OK;
    }
    else
    {
        /* ファイルがないか、長さが違うか、壊れている。key には書かない */
    }
    explicit_bzero(record, KEY_RECORD_LENGTH);
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    size_t i;
    NvM_FileName name;
    static uint8_t record[KEY_RECORD_LENGTH]; /* 同上 */
    Std_ReturnType result;

    name = KeyFile(keyId);
    result = E_NOT_OK;
    if (key != NULL)
    {
        for (i = 0U; i < CSM_KEY_LENGTH; i++)
        {
            record[i] = key[i];
            record[CSM_KEY_LENGTH + i] = (uint8_t)(key[i] ^ BYTE_MASK);
        }
        result = NvMFile_Replace(name, record, KEY_RECORD_LENGTH);
    }
    else
    {
        /* 書くものがない */
    }
    explicit_bzero(record, KEY_RECORD_LENGTH);
    return result;
}

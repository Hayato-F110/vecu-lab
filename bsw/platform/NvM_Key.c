/* 不揮発メモリーの真似のうち、鍵の読み書き。カウンターは NvM.c、ファイルの読み書きは NvM_File.c。 */
#include "NvM.h"

#include <stddef.h>
#include <string.h>

#include "Csm_Types.h"
#include "NvM_File.h"
#include "NvM_Folder.h"
#include "NvM_Place.h"

#define KEY_RECORD_LENGTH (32U) /* 鍵 16 バイトと、その反転 16 バイト */
#define KEY_KIND ("key")

_Static_assert(KEY_RECORD_LENGTH == (CSM_KEY_LENGTH * 2U), "鍵と、その反転の長さ");

static NvM_FileName KeyFile(uint8_t keyId);
static uint8_t IsIntact(const uint8_t *record);

/* cppcheck-suppress misra-c2012-8.9 ; DEV-003 */
static char KeyPath[NVM_PATH_LENGTH];

/* 読む側と書く側で、名前の部品を1か所にそろえる */
static NvM_FileName KeyFile(uint8_t keyId)
{
    NvM_FileName name;

    name.variable = NVM_KEY_FOLDER;
    name.kind = KEY_KIND;
    name.id = keyId;
    return name;
}

/* 鍵と反転が合っているか。違いを見つけても、途中でやめない */
static uint8_t IsIntact(const uint8_t *record)
{
    uint32_t i;
    uint8_t wrong;
    uint8_t intact;

    wrong = NO_BITS;
    intact = FALSE;
    if (record != NULL)
    {
        for (i = 0U; i < CSM_KEY_LENGTH; i++)
        {
            wrong |= (uint8_t)(record[i] ^ record[CSM_KEY_LENGTH + i] ^ BYTE_MASK);
        }
    }
    else
    {
        wrong = BYTE_MASK; /* 起きない。NvM_ReadKey は、いつも記録を渡す */
    }
    if (wrong == NO_BITS)
    {
        intact = TRUE;
    }
    else
    {
        /* 壊れている */
    }
    return intact;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    static uint8_t record[KEY_RECORD_LENGTH]; /* 鍵が入る。使い終わったら、すぐ消す */
    NvM_FileName name;
    uint8_t ok;
    Std_ReturnType result;

    name = KeyFile(keyId);
    result = E_NOT_OK;
    ok = NvMPlace_MakePath(KeyPath, name, NVM_STORED);
    if (ok == TRUE)
    {
        result = NvMFile_ReadExact(KeyPath, record, KEY_RECORD_LENGTH);
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    ok = IsIntact(record);
    if ((key != NULL) && (result == E_OK) && (ok == TRUE))
    {
        (void)memcpy(key, record, CSM_KEY_LENGTH);
    }
    else
    {
        result = E_NOT_OK; /* ファイルがないか、長さが違うか、壊れている。key には書かない */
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

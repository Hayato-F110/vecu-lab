/* 不揮発メモリーの真似のうち、カウンターのファイルの形と読み書き。同じ形の欄が2つあり、古いほうへ上書きする。
 * いつ書くかは NvM.c、ファイルの読み書きは NvM_File.c、置き場所を示す環境変数の名前は NvM_Folder.h。
 * 標準入出力を使うので、MISRA C の適用の外とする層（docs/standard/03-coding.md「適用の範囲」） */
#include "NvM_Slot.h"

#include <stddef.h>

#include "NvM.h"
#include "NvM_Folder.h"

/* 値と、その反転を続けて書く（壊れたことに気づくため） */
#define INVERTED_AT (sizeof(uint64_t))
/* カウンターのファイルは、同じ形の欄が2つ。古いほうへ上書きするので、途中で止まっても片方は残る。
 * 記憶装置が1度に書く大きさ（4096 バイト）より離し、片方を書く間に、もう片方が壊れないようにする */
#define SLOT_DISTANCE (4096U)
#define COUNTER_FILE_LENGTH (SLOT_DISTANCE + NVM_RECORD_LENGTH)

static NvM_FileName CounterFile(uint16_t blockId);
static void MakeRecord(uint8_t *record, uint64_t value);
static bool ReadRecord(const uint8_t *record, uint64_t *value);
static Std_ReturnType PickNewest(const uint8_t *content, NvM_Slot *slot, uint64_t *value);
static Std_ReturnType CheckMissing(void);

/* 読む側と書く側で、名前の部品を1か所にそろえる。違うと「ファイルなし＝工場出荷」と読み違え、再送を断れない
 */
static NvM_FileName CounterFile(uint16_t blockId)
{
    NvM_FileName name;

    name.variable = NVM_FOLDER;
    name.kind = "counter";
    name.id = blockId;
    return name;
}

static void MakeRecord(uint8_t *record, uint64_t value)
{
    uint32_t i;
    uint64_t rest;

    rest = value;
    if (record != NULL)
    {
        for (i = 0U; i < INVERTED_AT; i++)
        {
            record[i] = (uint8_t)(rest & BYTE_MASK); /* 小さい桁から並べる */
            record[INVERTED_AT + i] = (uint8_t)(record[i] ^ BYTE_MASK);
            rest >>= BITS_PER_BYTE;
        }
    }
    else
    {
        /* 書く場所がない */
    }
}

static bool ReadRecord(const uint8_t *record, uint64_t *value)
{
    uint32_t i;
    uint8_t wrong;
    bool ok;

    wrong = 0U;
    ok = (record != NULL) && (value != NULL);
    if (ok == true)
    {
        *value = 0U;
        for (i = 0U; i < INVERTED_AT; i++)
        {
            *value |= (uint64_t)record[i] << (BITS_PER_BYTE * i);
            wrong |= (uint8_t)(record[i] ^ record[INVERTED_AT + i] ^ BYTE_MASK);
        }
        ok = (wrong == 0U);
    }
    else
    {
        /* 読むものがない */
    }
    return ok;
}

/* 壊れていない欄のうち、大きいほうを選び、次はもう片方に書かせる。両方が壊れていれば E_NOT_OK */
static Std_ReturnType PickNewest(const uint8_t *content, NvM_Slot *slot, uint64_t *value)
{
    uint32_t i;
    bool ready;
    Std_ReturnType result;

    result = E_NOT_OK;
    ready = (content != NULL) && (slot != NULL) && (value != NULL);
    for (i = 0U; i < NVM_SLOT_COUNT; i++)
    {
        static uint64_t stored;
        uint32_t at;
        bool isNewest;

        at = i * SLOT_DISTANCE;
        isNewest = false;
        if (ready == true)
        {
            isNewest = ReadRecord(&content[at], &stored);
            isNewest = isNewest && ((result != E_OK) || (stored > *value));
        }
        else
        {
            /* 読むものがない */
        }
        if (isNewest == true)
        {
            *value = stored;
            slot->next = NVM_SLOT_COUNT - 1U - i;
            result = E_OK;
        }
        else
        {
            /* 壊れているか、もう片方より古い */
        }
    }
    return result;
}

/* カウンターのファイルがないとき、工場出荷の状態（E_NO_DATA）かを見分ける */
static Std_ReturnType CheckMissing(void)
{
    Std_ReturnType result;
    bool hasFolder;

    result = E_NO_DATA;
    hasFolder = NvMFile_CheckFolder(NVM_FOLDER, false);
    if (hasFolder == false)
    {
        /* フォルダごとないのは、工場出荷の状態ではなく、置き場所の間違い */
        result = E_NOT_OK;
    }
    else
    {
        /* ファイルだけがない（工場出荷の状態） */
    }
    return result;
}

Std_ReturnType NvMSlot_Read(NvM_Slot *slot, uint64_t *value)
{
    NvM_FileName name;
    static uint8_t content[COUNTER_FILE_LENGTH];
    Std_ReturnType result;
    bool ok;

    ok = (slot != NULL) && (value != NULL);
    if (ok == true)
    {
        name = CounterFile(slot->blockId);
        ok = NvMFile_MakePath(slot->path, name, NVM_STORED);
    }
    else
    {
        /* 読む場所がない */
    }
    result = E_NOT_OK;
    if (ok == true)
    {
        result = NvMFile_ReadExact(slot->path, content, COUNTER_FILE_LENGTH);
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    if (result == E_OK)
    {
        result = PickNewest(content, slot, value);
    }
    else if (result == E_NO_DATA)
    {
        result = CheckMissing();
    }
    else
    {
        /* 読めない */
    }
    return result;
}

/* 両方の欄が同じ値の、新しいファイルに置き換える */
Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    uint32_t i;
    NvM_FileName name;
    static uint8_t content[COUNTER_FILE_LENGTH];
    Std_ReturnType result;

    name = CounterFile(blockId);
    for (i = 0U; i < NVM_SLOT_COUNT; i++)
    {
        uint32_t at;

        at = i * SLOT_DISTANCE;
        MakeRecord(&content[at], value);
    }
    result = NvMFile_Replace(name, content, COUNTER_FILE_LENGTH);
    return result;
}

/* 1つの欄を選んで上書きする */
bool NvMSlot_Write(NvM_Slot *slot)
{
    NvM_FileName name;
    NvM_FilePart part;
    bool ok;

    ok = false;
    if (slot != NULL)
    {
        name = CounterFile(slot->blockId);
        ok = NvMFile_MakePath(slot->path, name, NVM_STORED);
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
    if (ok == true)
    {
        MakeRecord(slot->record, slot->value);
        part.data = slot->record;
        part.length = NVM_RECORD_LENGTH;
        part.at = slot->next * SLOT_DISTANCE;
        ok = NvMFile_Overwrite(slot->path, part);
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    return ok;
}

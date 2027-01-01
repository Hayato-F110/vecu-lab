/* 不揮発メモリーの真似のうち、カウンターのファイルの形と読み書き。同じ形の欄が2つあり、古いほうへ上書きする。
 * いつ書くかは NvM.c、ファイルの読み書きは NvM_File.c、置き場所を示す環境変数の名前は NvM_Folder.h。 */
#include "NvM_Slot.h"

#include <stddef.h>

#include "NvM.h"
#include "NvM_File.h"
#include "NvM_Folder.h"
#include "NvM_Place.h"

/* 値と、その反転を続けて書く（壊れたことに気づくため） */
#define INVERTED_AT (8U) /* 反転は、値（8 バイト）のすぐ後ろ */
/* カウンターのファイルは、同じ形の欄が2つ。古いほうへ上書きするので、途中で止まっても片方は残る。
 * 記憶装置が1度に書く大きさ（4096 バイト）より離し、片方を書く間に、もう片方が壊れないようにする */
#define SLOT_DISTANCE (4096U)
#define COUNTER_FILE_LENGTH (4112U) /* SLOT_DISTANCE の後ろに、2つ目の欄（NVM_RECORD_LENGTH） */
#define COUNTER_KIND ("counter")

static NvM_FileName CounterFile(uint16_t blockId);
static void MakeRecord(uint8_t *record, uint64_t value);
static uint8_t ReadRecord(const uint8_t *record, uint64_t *value);
static uint8_t TakeNewer(const uint8_t *record, uint8_t found, uint64_t *value);
static Std_ReturnType PickNewest(const uint8_t *slots, NvM_Slot *slot, uint64_t *value);
static Std_ReturnType CheckMissing(void);

static uint8_t Content[COUNTER_FILE_LENGTH]; /* ファイルの中身。使うのは、保存のプロセスではなく本体だけ */

/* 読む側と書く側で、名前の部品を1か所にそろえる。違うと「ファイルなし＝工場出荷」と読み違え、再送を断れない
 */
static NvM_FileName CounterFile(uint16_t blockId)
{
    NvM_FileName name;

    name.variable = NVM_FOLDER;
    name.kind = COUNTER_KIND;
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

static uint8_t ReadRecord(const uint8_t *record, uint64_t *value)
{
    uint32_t i;
    uint32_t shift;
    uint8_t wrong;
    uint8_t ok;

    wrong = 0U;
    if ((record != NULL) && (value != NULL))
    {
        *value = 0U;
        for (i = 0U; i < INVERTED_AT; i++)
        {
            shift = BITS_PER_BYTE * i;
            *value |= (uint64_t)record[i] << shift;
            wrong |= (uint8_t)(record[i] ^ record[INVERTED_AT + i] ^ BYTE_MASK);
        }
        if (wrong == NO_BITS)
        {
            ok = TRUE;
        }
        else
        {
            ok = FALSE;
        }
    }
    else
    {
        ok = FALSE; /* 読むものがない */
    }
    return ok;
}

/* 壊れていない欄で、今の値より大きければ（まだ値がなければ、いつも）、入れ替えて TRUE */
static uint8_t TakeNewer(const uint8_t *record, uint8_t found, uint64_t *value)
{
    static uint64_t stored;
    uint8_t ok;
    uint8_t taken;

    taken = FALSE;
    if ((record != NULL) && (value != NULL))
    {
        ok = ReadRecord(record, &stored);
        if ((ok == TRUE) && ((found == FALSE) || (stored > *value)))
        {
            *value = stored;
            taken = TRUE;
        }
        else
        {
            /* 壊れているか、もう片方より古い */
        }
    }
    else
    {
        /* 読むものがない */
    }
    stored = 0U;
    return taken;
}

/* 壊れていない欄のうち、大きいほうを選び、次はもう片方に書かせる。両方が壊れていれば E_NOT_OK */
static Std_ReturnType PickNewest(const uint8_t *slots, NvM_Slot *slot, uint64_t *value)
{
    Std_ReturnType result;
    uint32_t i;
    uint32_t at;
    uint8_t found;
    uint8_t taken;

    result = E_NOT_OK;
    found = FALSE;
    if ((slots != NULL) && (slot != NULL) && (value != NULL))
    {
        for (i = 0U; i < NVM_SLOT_COUNT; i++)
        {
            at = i * SLOT_DISTANCE;
            taken = TakeNewer(&slots[at], found, value);
            if (taken == TRUE)
            {
                slot->next = NVM_SLOT_COUNT - 1U - i;
                found = TRUE;
                result = E_OK;
            }
            else
            {
                /* この欄は使わない */
            }
        }
    }
    else
    {
        /* 読むものがない */
    }
    return result;
}

/* カウンターのファイルがないとき、工場出荷の状態（E_NO_DATA）かを見分ける */
static Std_ReturnType CheckMissing(void)
{
    Std_ReturnType result;
    uint8_t hasFolder;

    result = E_NO_DATA;
    hasFolder = NvMPlace_CheckFolder(NVM_FOLDER, FALSE);
    if (hasFolder == FALSE)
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
    Std_ReturnType result;
    uint8_t ok;

    if ((slot != NULL) && (value != NULL))
    {
        name = CounterFile(slot->blockId);
        ok = NvMPlace_MakePath(slot->path, name, NVM_STORED);
    }
    else
    {
        ok = FALSE; /* 読む場所がない */
    }
    result = E_NOT_OK;
    if (ok == TRUE)
    {
        result = NvMFile_ReadExact(slot->path, Content, COUNTER_FILE_LENGTH);
    }
    else
    {
        /* 名前が長すぎるか、環境変数がない */
    }
    if (result == E_OK)
    {
        result = PickNewest(Content, slot, value);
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
    Std_ReturnType result;
    uint32_t at;

    name = CounterFile(blockId);
    for (i = 0U; i < COUNTER_FILE_LENGTH; i++)
    {
        Content[i] = 0U; /* 前に読んだファイルの中身を、写さない */
    }
    for (i = 0U; i < NVM_SLOT_COUNT; i++)
    {
        at = i * SLOT_DISTANCE;
        MakeRecord(&Content[at], value);
    }
    result = NvMFile_Replace(name, Content, COUNTER_FILE_LENGTH);
    return result;
}

/* 1つの欄を選んで上書きする */
uint8_t NvMSlot_Write(NvM_Slot *slot)
{
    NvM_FileName name;
    NvM_FilePart part;
    uint8_t ok;

    ok = FALSE;
    if (slot != NULL)
    {
        name = CounterFile(slot->blockId);
        ok = NvMPlace_MakePath(slot->path, name, NVM_STORED);
    }
    else
    {
        /* 起きない。頼みごとは、いつもある */
    }
    if (ok == TRUE)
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

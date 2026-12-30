/* カウンターのファイルの、1つの欄の読み書き。NvM.c だけが使う */
#ifndef NVM_SLOT_H
#define NVM_SLOT_H

#include "NvM_Place.h"
#include "Std_Types.h"

#define NVM_SLOT_COUNT (2U)
#define NVM_RECORD_LENGTH (16U) /* 値と、その反転 */

/* 1つのカウンターの、書く場所と値。保存のスレッドは同時に動くので、作業用の path と record
 * もカウンターごとに持つ */
typedef struct
{
    uint32_t next; /* 次に書く欄。書けた欄の反対。失敗したら変えない（確かな欄を残すため） */
    uint16_t blockId;
    uint64_t value;
    char path[NVM_PATH_LENGTH];
    uint8_t record[NVM_RECORD_LENGTH];
} NvM_Slot;

_Static_assert(NVM_RECORD_LENGTH == (2U * sizeof(uint64_t)), "値と、その反転の長さ");

/* 新しいほうの欄を読み、次に書く欄を決める。ファイルがなければ E_NO_DATA（工場出荷の状態） */
Std_ReturnType NvMSlot_Read(NvM_Slot *slot, uint64_t *value);
/* slot->value を、次に書く欄へ、記憶装置まで書き込む */
uint8_t NvMSlot_Write(NvM_Slot *slot);

#endif

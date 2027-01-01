/* 不揮発メモリーの真似が使う、ファイルの読み書き。NvM_Slot.c と NvM_Key.c が使う */
#ifndef NVM_FILE_H
#define NVM_FILE_H

#include <stddef.h>

#include "NvM_Place.h"
#include "Std_Types.h"

/* 上書きする所と中身 */
typedef struct
{
    const uint8_t *data;
    size_t length;
    uint32_t at; /* ファイルの先頭からのバイト数 */
} NvM_FilePart;

/* ちょうど length バイトのファイルだけを読む。ファイルがなければ E_NO_DATA */
Std_ReturnType NvMFile_ReadExact(const char *path, uint8_t *data, size_t length);
/* ふつうのファイルの一部に上書きし、記憶装置まで書き込む */
uint8_t NvMFile_Overwrite(const char *path, NvM_FilePart part);
/* 新しいファイルに書き終えてから、名前を替える */
Std_ReturnType NvMFile_Replace(NvM_FileName name, const uint8_t *record, size_t length);

#endif

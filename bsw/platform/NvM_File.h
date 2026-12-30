/* 不揮発メモリーの真似が使う、ファイルの読み書き。NvM_Slot.c と NvM_Key.c が使う */
#ifndef NVM_FILE_H
#define NVM_FILE_H

#include <stddef.h>

#include "Std_Types.h"

#define NVM_PATH_LENGTH (512U)
#define NVM_STORED (".bin") /* 保存した値のファイルの、名前の終わり */

/* ファイルの名前の部品 */
typedef struct
{
    const char *variable; /* 置き場所を示す環境変数の名前 */
    const char *kind;
    unsigned int id;
} NvM_FileName;

/* 上書きする所と中身 */
typedef struct
{
    const uint8_t *data;
    size_t length;
    uint32_t at; /* ファイルの先頭からのバイト数 */
} NvM_FilePart;

/* path（NVM_PATH_LENGTH バイト）に、「フォルダ/種類_ECU の名前_番号＋suffix」を書く。作れなければ false */
bool NvMFile_MakePath(char *path, NvM_FileName name, const char *suffix);
/* フォルダを開けるか。sync なら、名前の変更を記憶装置まで書き込む */
bool NvMFile_CheckFolder(const char *variable, bool sync);
/* ちょうど length バイトのファイルだけを読む。ファイルがなければ E_NO_DATA */
Std_ReturnType NvMFile_ReadExact(const char *path, uint8_t *data, size_t length);
/* ふつうのファイルの一部に上書きし、記憶装置まで書き込む */
bool NvMFile_Overwrite(const char *path, NvM_FilePart part);
/* 新しいファイルに書き終えてから、名前を替える */
Std_ReturnType NvMFile_Replace(NvM_FileName name, const uint8_t *record, size_t length);

#endif

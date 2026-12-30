/* 不揮発メモリーの真似が使う、ファイルの名前と置き場所 */
#ifndef NVM_PLACE_H
#define NVM_PLACE_H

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

/* path（NVM_PATH_LENGTH バイト）に、「フォルダ/種類_ECU の名前_番号＋suffix」を書く。作れなければ false */
uint8_t NvMPlace_MakePath(char *path, NvM_FileName name, const char *suffix);
/* フォルダを開けるか。sync なら、名前の変更を記憶装置まで書き込む */
uint8_t NvMPlace_CheckFolder(const char *variable, uint8_t sync);

#endif

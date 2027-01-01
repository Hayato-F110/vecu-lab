/* カウンターを保存する、別のプロセスを作る・終わりを待つ。NvM.c だけが使う */
#ifndef NVM_PROCESS_H
#define NVM_PROCESS_H

#include "NvM_Port.h"
#include "Std_Types.h"

/* 番号 blockId のカウンターを保存するプロセスを1つ作り、頼む側の口を port に入れる。
 * 作った時点のメモリーが写るので、鍵を読む前に呼ぶ（SWR-047） */
uint8_t NvMProcess_Start(uint16_t blockId, NvM_Port *port);
/* 作ったプロセスの全部が終わったか。待たない。頼む向きを全部閉じてから呼ぶ */
uint8_t NvMProcess_HaveEnded(void);

#endif

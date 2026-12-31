/* カウンターを保存する、別のプロセス。NvM.c だけが使う */
#ifndef NVM_WORKER_H
#define NVM_WORKER_H

#include "NvM_Port.h"
#include "Std_Types.h"

/* 保存のプロセスの本体。頼まれるたびに保存し、記憶装置に書き終えてから返事をする。
 * 頼む側が閉じるか、壊れた頼みごとが届いたら、届いている分を終えて戻る */
void NvMWorker_Serve(NvM_Port port, uint16_t blockId);

#endif

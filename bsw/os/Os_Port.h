/* OS の層の中だけで使う口。上の層は Os.h を使う */
#ifndef OS_PORT_H
#define OS_PORT_H

#include "Std_Types.h"

/* Runnable を1つ動かし、終わるまで戻らない。だから、共有する値の排他が要らない */
void Os_RunTask(uint8_t index);

#endif

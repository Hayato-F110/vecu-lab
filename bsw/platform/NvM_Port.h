/* 保存のプロセスとの口。NvM.c・NvM_Process.c・NvM_Worker.c が使う */
#ifndef NVM_PORT_H
#define NVM_PORT_H

/* 番号の型（int）は、Linux が決めている。ほかの番号と取り違えないように、専用の型にする */
typedef struct
{
    int file;
} NvM_Port;

#endif

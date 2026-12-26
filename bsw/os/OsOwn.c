/* 自作の版：Runnable を、ふつうの関数として順に呼ぶ */
#include "Os_Port.h"

void Os_RunTask(uint8_t index)
{
    Os_Tasks[index].entry();
}

Std_ReturnType Os_Start(void (*body)(void))
{
    Std_ReturnType result = E_NOT_OK;

    if (Bsw_Ecu.taskCount <= OS_MAX_TASKS)
    {
        body();
        result = E_OK;
    }
    else
    {
        /* 表が大きすぎる。FreeRTOS の版と同じ上限で、始めずに断る */
    }
    return result;
}

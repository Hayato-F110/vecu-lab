/* 自作の版：Runnable を、ふつうの関数として順に呼ぶ */
#include "Os_Port.h"

#include "Bsw_Cfg.h"
#include "Os.h"

void Os_RunTask(uint8_t index)
{
    Os_CallTask(index);
}

Std_ReturnType Os_Start(void)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if (Bsw_Ecu.taskCount <= OS_MAX_TASKS)
    {
        Os_MainBody();
        result = E_OK;
    }
    else
    {
        /* 表が大きすぎる。FreeRTOS の版と同じ上限で、始めずに断る */
    }
    return result;
}

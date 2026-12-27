/* 自作の版：Runnable を、ふつうの関数として順に呼ぶ */
#include "Os_Port.h"

#include <stddef.h>

#include "Bsw_Cfg.h"
#include "Os.h"

void Os_RunTask(uint8_t index)
{
    Os_Tasks[index].entry();
}

Std_ReturnType Os_Start(void (*body)(void))
{
    Std_ReturnType result;
    bool usable;

    result = E_NOT_OK;
    usable = (body != NULL) && (Bsw_Ecu.taskCount <= OS_MAX_TASKS);
    if (usable == true)
    {
        body();
        result = E_OK;
    }
    else
    {
        /* 動かすものがないか、表が大きすぎる。FreeRTOS の版と同じ上限で、始めずに断る */
    }
    return result;
}

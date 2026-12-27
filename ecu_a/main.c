/* ecu_a（キー受付）の入口 */
#include <stddef.h>
#include <stdlib.h>

#include "EcuM.h"
#include "Std_Types.h"

int main(int argc, char *argv[])
{
    Std_ReturnType result;
    int code;

    (void)argc; /* argv は NULL で終わるので、数は要らない */
    result = E_NOT_OK;
    code = EXIT_FAILURE;
    if (argv != NULL)
    {
        result = EcuM_Run(argv);
    }
    else
    {
        /* 起きない。引数がなくても、argv はある */
    }
    if (result == E_OK)
    {
        code = EXIT_SUCCESS;
    }
    else
    {
        /* 理由は、標準エラーに出した */
    }
    return code;
}

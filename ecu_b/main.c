/* ecu_b（ドア制御）の入口 */
#include <stdlib.h>

#include "Bsw.h"

int main(int argc, char *argv[])
{
    (void)argc; /* argv は NULL で終わるので、数は要らない */
    return ((argv != NULL) && (EcuM_Run(argv) == E_OK)) ? EXIT_SUCCESS : EXIT_FAILURE;
}

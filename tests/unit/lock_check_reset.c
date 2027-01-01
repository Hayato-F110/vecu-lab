/* lock_check_reset.h の中身 */
#include "lock_check_reset.h"

#include "Rte.h"
#include "unlock_period.h" /* LockCheck.c より先。後だと、回数が替わらない */

/* 中の値を戻すため、ソースを直に取り込む */
#include "LockCheck.c" /* NOLINT */

void LockCheck_Reset(void)
{
    LastKnown = LOCKSTATE_UNKNOWN;
    StartTicks = 0U;
    IsUnknown = FALSE;
    IsStuck = FALSE;
    LockFault = FAULTSTATE_NONE;
    IsChecking = FALSE;
    IsOneTry = FALSE;
}

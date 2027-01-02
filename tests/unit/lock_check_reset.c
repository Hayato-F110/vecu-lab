/* lock_check_reset.h の中身 */
#include "lock_check_reset.h"

#include "Rte.h"
#include "unity.h"
#include "unlock_period.h" /* LockCheck.c より先。後だと、回数が替わらない */

/* 中の値を戻すため、ソースを直に取り込む */
#include "LockCheck.c" /* NOLINT */

void LockCheck_Reset(void)
{
    /* 替えた回数で確かめている。取り込む順番を変えると、ここで落ちる */
    TEST_ASSERT_EQUAL_UINT32(CHECK_AT_PERIOD, SMARTUNLOCK_STEP_LOCK_CHECK_COUNT);
    LastKnown = LOCKSTATE_UNKNOWN;
    StartTicks = 0U;
    IsUnknown = FALSE;
    IsStuck = FALSE;
    LockFault = FAULTSTATE_NONE;
    IsChecking = FALSE;
    IsOneTry = FALSE;
    MustSettle = FALSE;
    MayUnlockLate = FALSE;
}

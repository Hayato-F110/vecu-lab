/* LockCheck.h の中身 */
#include "LockCheck.h"

void LockCheck_Order(LockCommand_t command)
{
    (void)Rte_Write_SmartUnlock_LockOutput(command);
}

void LockCheck_Cancel(void)
{
}

LockCheck_Result LockCheck_Judge(DoorState_t door, VehicleMotion_t motion)
{
    (void)door;
    (void)motion;
    return LOCKRESULT_NONE;
}

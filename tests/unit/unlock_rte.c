/* unlock_rte.h の中身 */
#include "unlock_rte.h"

#include "count.h"
#include "unity.h"

static uint8_t RequestPending;
static KeyRequest_t RequestValue;
static DoorState_t FakeDoor;
static Std_ReturnType DoorResult;
static VehicleSpeed_t FakeSpeed;
static Std_ReturnType SpeedResult;
static uint32_t SpeedReads;
static LockCommand_t Lock;
static uint32_t LockWrites;
static FaultState_t Fault;
static uint32_t FaultWrites;
static FaultState_t SpeedLostFault;
static uint32_t SpeedLostWrites;
static UnlockDenied_t Denied;
static uint32_t DeniedCount;
static VehicleMotion_t Motion;
static uint32_t MotionWrites;

void Fake_Reset(void)
{
    RequestPending = FALSE;
    RequestValue = KEYREQUEST_NONE;
    FakeDoor = DOORSTATE_CLOSED;
    DoorResult = E_OK;
    FakeSpeed = 0U;
    SpeedResult = E_OK;
    SpeedReads = 0U;
    Lock = NOT_WRITTEN;
    LockWrites = 0U;
    Fault = FAULTSTATE_NONE;
    FaultWrites = 0U;
    SpeedLostFault = FAULTSTATE_NONE;
    SpeedLostWrites = 0U;
    Denied = 0U;
    DeniedCount = 0U;
    Motion = NOT_WRITTEN;
    MotionWrites = 0U;
}

void Fake_SetDoor(DoorState_t door)
{
    FakeDoor = door;
}

void Fake_SetDoorResult(Std_ReturnType result)
{
    DoorResult = result;
}

void Fake_SetSpeed(VehicleSpeed_t speed)
{
    FakeSpeed = speed;
}

void Fake_SetSpeedResult(Std_ReturnType result)
{
    SpeedResult = result;
}

LockCommand_t Fake_Lock(void)
{
    return Lock;
}

uint32_t Fake_LockWrites(void)
{
    return LockWrites;
}

FaultState_t Fake_Fault(void)
{
    return Fault;
}

uint32_t Fake_FaultWrites(void)
{
    return FaultWrites;
}

FaultState_t Fake_SpeedLost(void)
{
    return SpeedLostFault;
}

uint32_t Fake_SpeedLostWrites(void)
{
    return SpeedLostWrites;
}

UnlockDenied_t Fake_Denied(void)
{
    return Denied;
}

uint32_t Fake_DeniedCount(void)
{
    return DeniedCount;
}

VehicleMotion_t Fake_Motion(void)
{
    return Motion;
}

uint32_t Fake_MotionWrites(void)
{
    return MotionWrites;
}

uint32_t Fake_SpeedReads(void)
{
    return SpeedReads;
}

/* ---- RTE の代役 ---- */

Std_ReturnType Rte_Receive_SmartUnlock_UnlockRequest(KeyRequest_t *value)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(value);
    result = E_NO_DATA;
    if (RequestPending == TRUE)
    {
        *value = RequestValue;
        RequestPending = FALSE;
        result = E_OK;
    }
    else
    {
        /* 要求は届いていない */
    }
    return result;
}

Std_ReturnType Rte_Read_SmartUnlock_DoorInput(DoorState_t *value)
{
    TEST_ASSERT_NOT_NULL(value);
    *value = FakeDoor;
    return DoorResult;
}

Std_ReturnType Rte_Read_SmartUnlock_VehicleSpeed(VehicleSpeed_t *value)
{
    TEST_ASSERT_NOT_NULL(value);
    *value = FakeSpeed;
    Count_Up(&SpeedReads);
    return SpeedResult;
}

Std_ReturnType Rte_Write_SmartUnlock_LockOutput(LockCommand_t value)
{
    Std_ReturnType result;

    Lock = value;
    Count_Up(&LockWrites);
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Write_SmartUnlock_DoorFault(FaultState_t value)
{
    Std_ReturnType result;

    Fault = value;
    Count_Up(&FaultWrites);
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Write_SmartUnlock_SpeedLostFault(FaultState_t value)
{
    Std_ReturnType result;

    SpeedLostFault = value;
    Count_Up(&SpeedLostWrites);
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Send_SmartUnlock_UnlockDenied(UnlockDenied_t value)
{
    Std_ReturnType result;

    Denied = value;
    Count_Up(&DeniedCount);
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Write_SmartUnlock_VehicleMotion(VehicleMotion_t value)
{
    Std_ReturnType result;

    Motion = value;
    Count_Up(&MotionWrites);
    result = E_OK;
    return result;
}

/* ---- 道具 ---- */

void Steps(uint32_t count)
{
    uint32_t i;

    for (i = 0U; i < count; i++)
    {
        SmartUnlock_Step();
    }
}

void SendRequest(KeyRequest_t request)
{
    RequestPending = TRUE;
    RequestValue = request;
    SmartUnlock_Step();
}

void RequestUnlock(void)
{
    SendRequest(KEYREQUEST_UNLOCK);
}

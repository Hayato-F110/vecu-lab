/* SmartUnlock の C に、入力の CSV を1周期ずつ入れ、出力の CSV を書く（DTE-21。モデルとの比較用）。
 * 標準入力：request,door,speed　標準出力：lock,fault,deny,motion,state。値の意味は cases.py */
#include "Rte.h"
#include <stdio.h>
#include <stdlib.h>

/* 中の状態も比べるため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

static bool RequestPending;
static DoorState_t Door;
static VehicleSpeed_t Speed;
/* 0 は「まだ出していない」。C の名前の値は CSV の値と違うので、書かれたときに置き換える */
static unsigned int LockOut;
static unsigned int FaultOut;
static unsigned int DeniedOut;
static unsigned int MotionOut;

/* 決まりにない値は、比べる前に止める */
static void Stop(const char *reason)
{
    (void)fprintf(stderr, "smart_unlock_csv: %s\n", reason);
    exit(2);
}

/* 名前の値を CSV の値（一覧の何番目か ＋ first）に置き換える。一覧にない値は、近い値に読み替えずに止める */
static unsigned int ToCsv(unsigned int value, const unsigned int *names, unsigned int count,
                          unsigned int first)
{
    unsigned int found = count;

    for (unsigned int i = 0U; i < count; i++)
    {
        if (names[i] == value)
        {
            found = i;
        }
    }
    if (found == count)
    {
        Stop("C が、決まりにない値を出した");
    }
    return found + first;
}

Std_ReturnType Rte_Receive_SmartUnlock_UnlockRequest(KeyRequest_t *value)
{
    Std_ReturnType result = E_NO_DATA;

    if (RequestPending)
    {
        *value = KEYREQUEST_UNLOCK;
        RequestPending = false;
        result = E_OK;
    }
    return result;
}

Std_ReturnType Rte_Read_SmartUnlock_DoorInput(DoorState_t *value)
{
    *value = Door;
    return E_OK;
}

Std_ReturnType Rte_Read_SmartUnlock_VehicleSpeed(VehicleSpeed_t *value)
{
    *value = Speed;
    return E_OK;
}

Std_ReturnType Rte_Write_SmartUnlock_LockOutput(LockCommand_t value)
{
    static const unsigned int names[] = {LOCKCOMMAND_LOCK, LOCKCOMMAND_UNLOCK};

    LockOut = ToCsv((unsigned int)value, names, 2U, 1U);
    return E_OK;
}

Std_ReturnType Rte_Write_SmartUnlock_DoorFault(FaultState_t value)
{
    static const unsigned int names[] = {FAULTSTATE_NONE, FAULTSTATE_ACTIVE};

    FaultOut = ToCsv((unsigned int)value, names, 2U, 0U);
    return E_OK;
}

Std_ReturnType Rte_Send_SmartUnlock_UnlockDenied(UnlockDenied_t value)
{
    static const unsigned int names[] = {UNLOCKDENIED_MOVING, UNLOCKDENIED_SPEED_UNKNOWN};

    if (DeniedOut != 0U)
    {
        Stop("1周期に2回、断った理由が出た");
    }
    DeniedOut = ToCsv((unsigned int)value, names, 2U, 1U);
    return E_OK;
}

Std_ReturnType Rte_Write_SmartUnlock_VehicleMotion(VehicleMotion_t value)
{
    static const unsigned int names[] = {VEHICLEMOTION_UNKNOWN, VEHICLEMOTION_STOPPED, VEHICLEMOTION_MOVING};

    MotionOut = ToCsv((unsigned int)value, names, 3U, 0U);
    return E_OK;
}

static DoorState_t ToDoor(unsigned int value)
{
    DoorState_t door = DOORSTATE_UNKNOWN;

    if (value == 1U)
    {
        door = DOORSTATE_CLOSED;
    }
    else if (value == 2U)
    {
        door = DOORSTATE_OPEN;
    }
    return door;
}

static unsigned int FromState(State state)
{
    static const unsigned int names[] = {STATE_INIT, STATE_LOCKED, STATE_WAITING, STATE_HOLD};

    return ToCsv((unsigned int)state, names, 4U, 0U);
}

int main(void)
{
    char line[64];
    unsigned int request;
    unsigned int door;
    unsigned int speed;

    if (fgets(line, (int)sizeof(line), stdin) == NULL)
    {
        Stop("見出しがない");
    }
    (void)puts("lock,fault,deny,motion,state");
    while (fgets(line, (int)sizeof(line), stdin) != NULL)
    {
        char rest;

        if ((sscanf(line, "%u,%u,%u %c", &request, &door, &speed, &rest) != 3) || (request > 1U) ||
            (door > 2U) || ((speed > 250U) && (speed != 254U)))
        {
            Stop("入力の行が、決まりと違う");
        }
        RequestPending = (request == 1U);
        Door = ToDoor(door);
        Speed = (speed == 254U) ? VEHICLESPEED_UNKNOWN : (VehicleSpeed_t)speed;
        DeniedOut = 0U;
        SmartUnlock_Step();
        (void)printf("%u,%u,%u,%u,%u\n", LockOut, FaultOut, DeniedOut, MotionOut, FromState(Current));
    }
    return 0;
}

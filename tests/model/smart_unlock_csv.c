/* SmartUnlock の C に、入力の CSV を1周期ずつ入れ、出力の CSV を書く（モデルとの比較用）。
 * 標準入力：request,door,speed　標準出力：lock,fault,deny,motion,state。値の意味は cases.py */
#include "Rte.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "csv_row.h"

/* 中の状態も比べるため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define CSV_DOOR_CLOSED (1U) /* CSV のドアの値。0 は、開閉が分からない */
#define MAX_NAMES (4U)
#define STOP_FORMAT ("smart_unlock_csv: %s\n")
#define TEXT_BAD_OUTPUT ("C が、決まりにない値を出した")
#define TEXT_TWO_REASONS ("1周期に2回、断った理由が出た")
#define TEXT_LOCK_FAULT ("錠がいつも動くのに、故障が出た")
#define ROW_FORMAT ("%u,%u,%u,%u,%u\n")
#define TEXT_BAD_INPUT ("入力が、決まりと違う")
#define NOT_DENIED (0U)

/* C の値を CSV の値に置き換える表。CSV の値は、names の何番目か ＋ first */
typedef struct
{
    uint32_t names[MAX_NAMES];
    uint32_t count;
    uint32_t first;
} NameList;

static void Stop(const char *reason);
static uint32_t ToCsv(uint32_t value, NameList list);
static DoorState_t ToDoor(uint32_t value);

static const NameList Locks = {{LOCKCOMMAND_LOCK, LOCKCOMMAND_UNLOCK}, 2U, 1U};
static const NameList Faults = {{FAULTSTATE_NONE, FAULTSTATE_ACTIVE}, 2U, 0U};
static const NameList Denials = {{UNLOCKDENIED_MOVING, UNLOCKDENIED_SPEED_UNKNOWN}, 2U, 1U};
static const NameList Motions = {
    {VEHICLEMOTION_UNKNOWN, VEHICLEMOTION_STOPPED, VEHICLEMOTION_MOVING}, 3U, 0U};
static const NameList States = {{STATE_INIT, STATE_LOCKED, STATE_WAITING, STATE_HOLD}, 4U, 0U};

static uint8_t RequestPending;
static DoorState_t CurrentDoor;
static VehicleSpeed_t Speed;
static LockState_t LockNow; /* 指示のとおりに、すぐ動く錠。モデルには錠がない */
/* 0 は「まだ出していない」。C の名前の値は CSV の値と違うので、書かれたときに置き換える */
static uint32_t LockOut;
static uint32_t FaultOut;
static uint32_t DeniedOut;
static uint32_t MotionOut;

/* 決まりにない値は、比べる前に止める */
static void Stop(const char *reason)
{
    if (reason != NULL)
    {
        (void)fprintf(stderr, STOP_FORMAT, reason); /* 終わりの番号でも分かる */
    }
    else
    {
        /* 理由がなくても止める */
    }
    exit(CSV_BAD_INPUT);
}

/* 表にない値は、近い値に読み替えずに止める */
static uint32_t ToCsv(uint32_t value, NameList list)
{
    uint32_t i;
    uint32_t result;
    uint32_t found;

    found = MAX_NAMES;
    for (i = 0U; i < list.count; i++)
    {
        if (list.names[i] == value)
        {
            found = i;
        }
        else
        {
            /* ほかの名前 */
        }
    }
    if (found >= list.count)
    {
        Stop(TEXT_BAD_OUTPUT);
    }
    else
    {
        /* 表にある */
    }
    result = found + list.first;
    return result;
}

Std_ReturnType Rte_Receive_SmartUnlock_UnlockRequest(KeyRequest_t *value)
{
    Std_ReturnType result;

    result = E_NO_DATA;
    if (value == NULL)
    {
        result = E_NOT_OK;
    }
    else if (RequestPending == TRUE)
    {
        *value = KEYREQUEST_UNLOCK;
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
    Std_ReturnType result;

    result = E_NOT_OK;
    if (value != NULL)
    {
        *value = CurrentDoor;
        result = E_OK;
    }
    else
    {
        /* 渡す先がない */
    }
    return result;
}

Std_ReturnType Rte_Read_SmartUnlock_VehicleSpeed(VehicleSpeed_t *value)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if (value != NULL)
    {
        *value = Speed;
        result = E_OK;
    }
    else
    {
        /* 渡す先がない */
    }
    return result;
}

Std_ReturnType Rte_Write_SmartUnlock_LockOutput(LockCommand_t value)
{
    Std_ReturnType result;

    LockOut = ToCsv(value, Locks);
    LockNow = LOCKSTATE_UNLOCKED;
    if (value == LOCKCOMMAND_LOCK)
    {
        LockNow = LOCKSTATE_LOCKED;
    }
    else
    {
        /* 解錠。決まりにない値なら、上で止まっている */
    }
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Read_SmartUnlock_LockInput(LockState_t *value)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if (value != NULL)
    {
        *value = LockNow;
        result = E_OK;
    }
    else
    {
        /* 渡す先がない */
    }
    return result;
}

/* 錠が動かない故障は、モデルにないので比べない。錠はいつも動くので、書かれたら間違い */
Std_ReturnType Rte_Write_SmartUnlock_LockFault(FaultState_t value)
{
    Std_ReturnType result;

    (void)value;
    Stop(TEXT_LOCK_FAULT);
    result = E_NOT_OK;
    return result;
}

Std_ReturnType Rte_Write_SmartUnlock_DoorFault(FaultState_t value)
{
    Std_ReturnType result;

    FaultOut = ToCsv(value, Faults);
    result = E_OK;
    return result;
}

/* 車速が届かない故障は、モデルにないので比べない（docs/model-comparison.md）。いつも届いているので、書かれない
 */
Std_ReturnType Rte_Write_SmartUnlock_SpeedLostFault(FaultState_t value)
{
    Std_ReturnType result;

    (void)value; /* 比べない */
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Send_SmartUnlock_UnlockDenied(UnlockDenied_t value)
{
    Std_ReturnType result;

    if (DeniedOut != NOT_DENIED)
    {
        Stop(TEXT_TWO_REASONS);
    }
    else
    {
        /* この周期で初めて */
    }
    DeniedOut = ToCsv(value, Denials);
    result = E_OK;
    return result;
}

Std_ReturnType Rte_Write_SmartUnlock_VehicleMotion(VehicleMotion_t value)
{
    Std_ReturnType result;

    MotionOut = ToCsv(value, Motions);
    result = E_OK;
    return result;
}

static DoorState_t ToDoor(uint32_t value)
{
    DoorState_t door;

    door = DOORSTATE_UNKNOWN;
    if (value == CSV_DOOR_CLOSED)
    {
        door = DOORSTATE_CLOSED;
    }
    else if (value == CSV_DOOR_OPEN)
    {
        door = DOORSTATE_OPEN;
    }
    else
    {
        /* 開閉が分からない */
    }
    return door;
}

/* 1周期動かし、出力を1行書く */
void Csv_Step(Csv_Row row)
{
    uint32_t state;

    if (row.request == CSV_REQUEST)
    {
        RequestPending = TRUE;
    }
    else
    {
        RequestPending = FALSE;
    }
    CurrentDoor = ToDoor(row.door);
    Speed = VEHICLESPEED_UNKNOWN;
    if (row.speed != CSV_SPEED_UNKNOWN)
    {
        Speed = (VehicleSpeed_t)row.speed;
    }
    else
    {
        /* 分からない */
    }
    DeniedOut = NOT_DENIED;
    SmartUnlock_Step();
    state = ToCsv((uint32_t)Current, States);
    /* 出なければ、比べる側で落ちる */
    (void)printf(ROW_FORMAT, LockOut, FaultOut, DeniedOut, MotionOut, state);
}

int main(void)
{
    int answer;
    Csv_Result result;

    LockNow = LOCKSTATE_UNLOCKED;
    result = Csv_Run();
    if (result != CSV_END)
    {
        Stop(TEXT_BAD_INPUT);
    }
    else
    {
        /* 最後まで読めた */
    }
    answer = EXIT_SUCCESS;
    return answer;
}

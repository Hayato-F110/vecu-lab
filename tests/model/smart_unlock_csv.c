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

/* C の値を CSV の値に置き換える表。CSV の値は、names の何番目か ＋ first */
typedef struct
{
    uint32_t names[MAX_NAMES];
    uint32_t count;
    uint32_t first;
} NameList;

static const NameList Locks = {{LOCKCOMMAND_LOCK, LOCKCOMMAND_UNLOCK}, 2U, 1U};
static const NameList Faults = {{FAULTSTATE_NONE, FAULTSTATE_ACTIVE}, 2U, 0U};
static const NameList Denials = {{UNLOCKDENIED_MOVING, UNLOCKDENIED_SPEED_UNKNOWN}, 2U, 1U};
static const NameList Motions = {
    {VEHICLEMOTION_UNKNOWN, VEHICLEMOTION_STOPPED, VEHICLEMOTION_MOVING}, 3U, 0U};
static const NameList States = {{STATE_INIT, STATE_LOCKED, STATE_WAITING, STATE_HOLD}, 4U, 0U};

static bool RequestPending;
static DoorState_t Door;
static VehicleSpeed_t Speed;
/* 0 は「まだ出していない」。C の名前の値は CSV の値と違うので、書かれたときに置き換える */
static uint32_t LockOut;
static uint32_t FaultOut;
static uint32_t DeniedOut;
static uint32_t MotionOut;

static void Stop(const char *reason);
static uint32_t ToCsv(uint32_t value, NameList list);
static DoorState_t ToDoor(uint32_t value);
static void Step(Csv_Row row);
static Csv_Result ReadAndStep(void);

/* 決まりにない値は、比べる前に止める */
static void Stop(const char *reason)
{
    if (reason != NULL)
    {
        (void)fprintf(stderr, "smart_unlock_csv: %s\n", reason); /* 終わりの番号でも分かる */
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
        Stop("C が、決まりにない値を出した");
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
    else if (RequestPending == true)
    {
        *value = KEYREQUEST_UNLOCK;
        RequestPending = false;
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
        *value = Door;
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
    LockOut = ToCsv(value, Locks);
    return E_OK;
}

Std_ReturnType Rte_Write_SmartUnlock_DoorFault(FaultState_t value)
{
    FaultOut = ToCsv(value, Faults);
    return E_OK;
}

Std_ReturnType Rte_Send_SmartUnlock_UnlockDenied(UnlockDenied_t value)
{
    if (DeniedOut != 0U)
    {
        Stop("1周期に2回、断った理由が出た");
    }
    else
    {
        /* この周期で初めて */
    }
    DeniedOut = ToCsv(value, Denials);
    return E_OK;
}

Std_ReturnType Rte_Write_SmartUnlock_VehicleMotion(VehicleMotion_t value)
{
    MotionOut = ToCsv(value, Motions);
    return E_OK;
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
static void Step(Csv_Row row)
{
    uint32_t state;

    RequestPending = (row.request == 1U);
    Door = ToDoor(row.door);
    Speed = VEHICLESPEED_UNKNOWN;
    if (row.speed != CSV_SPEED_UNKNOWN)
    {
        Speed = (VehicleSpeed_t)row.speed;
    }
    else
    {
        /* 分からない */
    }
    DeniedOut = 0U;
    SmartUnlock_Step();
    state = ToCsv((uint32_t)Current, States);
    /* 出なければ、比べる側で落ちる */
    (void)printf("%u,%u,%u,%u,%u\n", LockOut, FaultOut, DeniedOut, MotionOut, state);
}

/* 1行読めたら、1周期動かす */
static Csv_Result ReadAndStep(void)
{
    static Csv_Row row;
    Csv_Result result;

    result = Csv_Read(&row);
    if (result == CSV_ROW)
    {
        Step(row);
    }
    else
    {
        /* 終わったか、決まりと違う行があった */
    }
    return result;
}

int main(void)
{
    Csv_Result result;
    uint32_t i;

    result = Csv_SkipHeader();
    (void)puts("lock,fault,deny,motion,state"); /* 出なければ、比べる側で落ちる */
    for (i = 0U; i < CSV_MAX_ROWS; i++)
    {
        if (result == CSV_ROW)
        {
            result = ReadAndStep();
        }
        else
        {
            /* もう動かさない */
        }
    }
    if (result != CSV_END)
    {
        Stop("入力が、決まりと違う");
    }
    else
    {
        /* 最後まで読めた */
    }
    return EXIT_SUCCESS;
}

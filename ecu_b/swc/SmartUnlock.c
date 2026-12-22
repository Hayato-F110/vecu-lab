/* スマートアンロックの SWC。状態の表と要求は docs/standard/02-requirements.md。
 * 届く要求は、BSW が復号・認証・再送の検知を済ませたものだけ。この SWC は暗号も鍵も知らない。 */
#include "Rte.h"

#define RELOCK_TIMEOUT_TICKS (SMARTUNLOCK_RELOCK_TIMEOUT_MS / RTE_TICK_MS)

typedef enum
{
    STATE_INIT,    /* 起動の直後。最初の周期で施錠を出す */
    STATE_LOCKED,  /* 施錠 */
    STATE_WAITING, /* 解錠し、ドアが開くのを待っている（10秒を数えている） */
    STATE_HOLD     /* 解錠のまま。ドアが開いたか、開閉が分からない。自動では施錠しない */
} State;

static State Current = STATE_INIT;
static uint32_t ElapsedTicks = 0U;
/* DEV-003：単体テストが戻せるように、ファイルの範囲に置く */
/* cppcheck-suppress misra-c2012-8.9 */
static FaultState_t Fault = FAULTSTATE_NONE;

static void Unlock(DoorState_t door)
{
    (void)Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_UNLOCK);
    ElapsedTicks = 0U;
    Current = (door == DOORSTATE_OPEN) ? STATE_HOLD : STATE_WAITING;
}

static void ReportFault(DoorState_t door)
{
    const FaultState_t now = (door == DOORSTATE_UNKNOWN) ? FAULTSTATE_ACTIVE : FAULTSTATE_NONE;

    if (now != Fault)
    {
        Fault = now;
        (void)Rte_Write_SmartUnlock_DoorFault(now);
    }
}

static void Wait(DoorState_t door)
{
    ElapsedTicks++;
    if (door == DOORSTATE_OPEN)
    {
        /* 10秒ちょうどに開いたときも、開いた方を先に見るので施錠しない（SWR-004） */
        Current = STATE_HOLD;
    }
    else if (ElapsedTicks >= RELOCK_TIMEOUT_TICKS)
    {
        if (door == DOORSTATE_CLOSED)
        {
            (void)Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK);
            Current = STATE_LOCKED;
        }
        else
        {
            /* 開いているかもしれないドアは施錠しない（SWR-006） */
            Current = STATE_HOLD;
        }
    }
    else
    {
        /* 10秒たっていない。待ち続ける */
    }
}

void SmartUnlock_Step(void)
{
    KeyRequest_t request = KEYREQUEST_NONE;
    DoorState_t door = DOORSTATE_UNKNOWN;
    bool requested;

    if (Rte_Read_SmartUnlock_DoorInput(&door) != E_OK)
    {
        door = DOORSTATE_UNKNOWN;
    }
    ReportFault(door);
    requested = (Rte_Receive_SmartUnlock_UnlockRequest(&request) == E_OK) && (request == KEYREQUEST_UNLOCK);

    if (Current == STATE_INIT)
    {
        (void)Rte_Write_SmartUnlock_LockOutput(LOCKCOMMAND_LOCK);
        Current = STATE_LOCKED;
    }

    if (requested)
    {
        Unlock(door);
    }
    else if (Current == STATE_WAITING)
    {
        Wait(door);
    }
    else
    {
        /* 施錠・解錠のまま：要求が来るまで変えない */
    }
}

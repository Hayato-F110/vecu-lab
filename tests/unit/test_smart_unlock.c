/* スマートアンロックの SWC の単体テスト。RTE を差し替え、1回の Step を 10 ms とみなす。
 * 名前の SWR-xxx は docs/standard/02-requirements.md の要求 */
#include "Rte.h"
#include "unity.h"

/* 周期を変えても10秒が変わらないことを見るため、CMake が 20 ms の版も作る */
#ifndef TEST_STEP_PERIOD_MS
#define TEST_STEP_PERIOD_MS (10U)
#endif
#undef SMARTUNLOCK_STEP_PERIOD_MS
#define SMARTUNLOCK_STEP_PERIOD_MS TEST_STEP_PERIOD_MS

/* 中の状態をテストごとに戻すため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

static bool RequestPending;
static KeyRequest_t RequestValue;
static DoorState_t Door;
static Std_ReturnType DoorResult;
static LockCommand_t Lock;
static uint32_t LockWrites;
static FaultState_t FaultOut;
static uint32_t FaultWrites;

Std_ReturnType Rte_Receive_SmartUnlock_UnlockRequest(KeyRequest_t *value)
{
    Std_ReturnType result = E_NO_DATA;

    if (RequestPending)
    {
        *value = RequestValue;
        RequestPending = false;
        result = E_OK;
    }
    return result;
}

Std_ReturnType Rte_Read_SmartUnlock_DoorInput(DoorState_t *value)
{
    *value = Door;
    return DoorResult;
}

Std_ReturnType Rte_Write_SmartUnlock_LockOutput(LockCommand_t value)
{
    Lock = value;
    LockWrites++;
    return E_OK;
}

Std_ReturnType Rte_Write_SmartUnlock_DoorFault(FaultState_t value)
{
    FaultOut = value;
    FaultWrites++;
    return E_OK;
}

static void Steps(uint32_t count)
{
    for (uint32_t i = 0U; i < count; i++)
    {
        SmartUnlock_Step();
    }
}

static void RequestUnlock(void)
{
    RequestPending = true;
    RequestValue = KEYREQUEST_UNLOCK;
    Steps(1U);
}

void setUp(void)
{
    Current = STATE_INIT;
    ElapsedTicks = 0U;
    Fault = FAULTSTATE_NONE;
    RequestPending = false;
    Door = DOORSTATE_CLOSED;
    DoorResult = E_OK;
    Lock = 0xFFU;
    LockWrites = 0U;
    FaultOut = FAULTSTATE_NONE;
    FaultWrites = 0U;
}

void tearDown(void)
{
}

static void SWR002_starts_locked(void)
{
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT32(1U, LockWrites);
}

static void SWR002_does_not_lock_open_or_unknown_door_at_start(void)
{
    Door = DOORSTATE_UNKNOWN;
    Steps(5000U);
    Door = DOORSTATE_OPEN;
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT32(0U, LockWrites);
    Door = DOORSTATE_CLOSED;
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    TEST_ASSERT_EQUAL_UINT32(1U, LockWrites);
}

static void SWR002_accepts_request_before_first_lock(void)
{
    Door = DOORSTATE_OPEN;
    Steps(1U);
    RequestUnlock();
    Door = DOORSTATE_CLOSED;
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR002_unlocks_on_request(void)
{
    Steps(1U);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR002_ignores_request_none(void)
{
    Steps(1U);
    RequestPending = true;
    RequestValue = KEYREQUEST_NONE;
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR003_relocks_exactly_at_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(999U); /* 9.99 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    Steps(1U); /* 10.00 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR003_10s_does_not_depend_on_period(void)
{
    Steps(1U);
    RequestUnlock();
    Steps((10000U / TEST_STEP_PERIOD_MS) - 1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR004_door_open_stops_timer_and_close_does_not_relock(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(500U);
    Door = DOORSTATE_OPEN;
    Steps(1U);
    Door = DOORSTATE_CLOSED;
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR004_door_open_wins_at_exactly_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(999U);
    Door = DOORSTATE_OPEN;
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR004_unlock_with_door_already_open_never_relocks(void)
{
    Steps(1U);
    Door = DOORSTATE_OPEN;
    RequestUnlock();
    Door = DOORSTATE_CLOSED;
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR005_second_request_restarts_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(900U);
    RequestUnlock();
    Steps(999U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR005_request_after_hold_starts_timer_again(void)
{
    Steps(1U);
    Door = DOORSTATE_OPEN;
    RequestUnlock();
    Door = DOORSTATE_CLOSED;
    RequestUnlock();
    Steps(1000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR006_unknown_door_is_not_relocked_and_is_reported(void)
{
    Steps(1U);
    RequestUnlock();
    Door = DOORSTATE_UNKNOWN;
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, FaultOut);
    TEST_ASSERT_EQUAL_UINT32(1U, FaultWrites);
}

static void SWR006_read_failure_is_treated_as_unknown(void)
{
    Steps(1U);
    RequestUnlock();
    DoorResult = E_NOT_OK;
    Steps(5000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, FaultOut);
}

static void SWR006_fault_clears_and_timer_still_relocks_when_door_known_again(void)
{
    Steps(1U);
    RequestUnlock();
    Door = DOORSTATE_UNKNOWN;
    Steps(500U);
    Door = DOORSTATE_CLOSED;
    Steps(500U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, FaultOut);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR003_10s_does_not_depend_on_period);
    /* ほかのテストは、1回の Step を 10 ms とみなして書いてある */
    if (TEST_STEP_PERIOD_MS == 10U)
    {
        RUN_TEST(SWR002_starts_locked);
        RUN_TEST(SWR002_does_not_lock_open_or_unknown_door_at_start);
        RUN_TEST(SWR002_accepts_request_before_first_lock);
        RUN_TEST(SWR002_unlocks_on_request);
        RUN_TEST(SWR002_ignores_request_none);
        RUN_TEST(SWR003_relocks_exactly_at_10s);
        RUN_TEST(SWR004_door_open_stops_timer_and_close_does_not_relock);
        RUN_TEST(SWR004_door_open_wins_at_exactly_10s);
        RUN_TEST(SWR004_unlock_with_door_already_open_never_relocks);
        RUN_TEST(SWR005_second_request_restarts_10s);
        RUN_TEST(SWR005_request_after_hold_starts_timer_again);
        RUN_TEST(SWR006_unknown_door_is_not_relocked_and_is_reported);
        RUN_TEST(SWR006_read_failure_is_treated_as_unknown);
        RUN_TEST(SWR006_fault_clears_and_timer_still_relocks_when_door_known_again);
    }
    return UNITY_END();
}

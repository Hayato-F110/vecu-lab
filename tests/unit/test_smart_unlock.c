/* スマートアンロックの SWC の単体テスト（再施錠）。RTE の代役は unlock_rte.h。1回の Step を 10 ms とみなす。
 * 名前の SWR-xxx は docs/standard/02-requirements.md の要求。車速は test_smart_unlock_speed.c */
#include "Rte.h"
#include "Std_Types.h"
#include "unity.h"
#include "unlock_rte.h"

/* 周期を変えても10秒が変わらないことを見るため、CMake が 20 ms の版も作る。
 * BEFORE_10S_AT_PERIOD は、10秒の1回前。SWC の側の回数とは別に、ここに書く */
#ifndef TEST_STEP_PERIOD_MS
#define TEST_STEP_PERIOD_MS (10U)
#endif
#if TEST_STEP_PERIOD_MS == 10U
#define BEFORE_10S_AT_PERIOD (999U) /* SWC は、生成器が計算した回数のまま確かめる */
#elif TEST_STEP_PERIOD_MS == 20U
#define BEFORE_10S_AT_PERIOD (499U)
#undef SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT
#define SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT (500U)
#else
#error "この周期の、10秒の回数を足す"
#endif

/* 中の状態をテストごとに戻すため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define LONG_WHILE (5000U)     /* 50 秒。再施錠の10秒を、大きく超える */
#define JUST_BEFORE_10S (999U) /* 9.99 秒 */

static void SWR002_starts_locked(void);
static void SWR002_does_not_lock_open_or_unknown_door_at_start(void);
static void SWR002_accepts_request_before_first_lock(void);
static void SWR002_unlocks_on_request(void);
static void SWR002_ignores_request_none(void);
static void SWR003_relocks_exactly_at_10s(void);
static void SWR003_10s_does_not_depend_on_period(void);
static void SWR004_door_open_stops_timer_and_close_does_not_relock(void);
static void SWR004_door_open_wins_at_exactly_10s(void);
static void SWR004_unlock_with_door_already_open_never_relocks(void);
static void SWR005_second_request_restarts_10s(void);
static void SWR005_request_after_hold_starts_timer_again(void);
static void SWR006_unknown_door_is_not_relocked_and_is_reported(void);
static void SWR006_read_failure_is_treated_as_unknown(void);
static void SWR006_fault_clears_and_timer_still_relocks_when_door_known_again(void);

void setUp(void)
{
    Current = STATE_INIT;
    ElapsedTicks = 0U;
    Fault = FAULTSTATE_NONE;
    Fake_Reset();
}

void tearDown(void)
{
}

static void SWR002_starts_locked(void)
{
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
}

static void SWR002_does_not_lock_open_or_unknown_door_at_start(void)
{
    Fake_SetDoor(DOORSTATE_UNKNOWN);
    Steps(LONG_WHILE);
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
}

static void SWR002_accepts_request_before_first_lock(void)
{
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(1U);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR002_unlocks_on_request(void)
{
    Steps(1U);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR002_ignores_request_none(void)
{
    Steps(1U);
    Request(KEYREQUEST_NONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR003_relocks_exactly_at_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(1U); /* 10.00 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR003_10s_does_not_depend_on_period(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(BEFORE_10S_AT_PERIOD);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR004_door_open_stops_timer_and_close_does_not_relock(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(500U);
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(1U);
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR004_door_open_wins_at_exactly_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR004_unlock_with_door_already_open_never_relocks(void)
{
    Steps(1U);
    Fake_SetDoor(DOORSTATE_OPEN);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR005_second_request_restarts_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(900U);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR005_request_after_hold_starts_timer_again(void)
{
    Steps(1U);
    Fake_SetDoor(DOORSTATE_OPEN);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_CLOSED);
    RequestUnlock();
    Steps(1000U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR006_unknown_door_is_not_relocked_and_is_reported(void)
{
    Steps(1U);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_UNKNOWN);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_Fault());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_FaultWrites());
}

static void SWR006_read_failure_is_treated_as_unknown(void)
{
    Steps(1U);
    RequestUnlock();
    Fake_SetDoorResult(E_NOT_OK);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_Fault());
}

static void SWR006_fault_clears_and_timer_still_relocks_when_door_known_again(void)
{
    Steps(1U);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_UNKNOWN);
    Steps(500U);
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(500U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_Fault());
}

int main(void)
{
    int failed;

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
    else
    {
        /* 周期を変えた版は、上の1つだけを見る */
    }
    failed = UNITY_END();
    return failed;
}

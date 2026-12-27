/* スマートアンロックの SWC の単体テスト。RTE を差し替え、1回の Step を 10 ms とみなす。
 * 名前の SWR-xxx は docs/standard/02-requirements.md の要求 */
#include "Rte.h"
#include "Std_Types.h"
#include "unity.h"

/* 周期を変えても10秒が変わらないことを見るため、CMake が 20 ms の版も作る */
#ifndef TEST_STEP_PERIOD_MS
#define TEST_STEP_PERIOD_MS (10U)
#endif
/* 10 ms の版は、生成器が計算した回数のまま確かめる */
#if TEST_STEP_PERIOD_MS != 10U
#undef SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT
#define SMARTUNLOCK_STEP_RELOCK_TIMEOUT_COUNT (10000U / TEST_STEP_PERIOD_MS)
#endif

/* 中の状態をテストごとに戻すため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define LONG_WHILE (5000U)     /* 50 秒。再施錠の10秒を、大きく超える */
#define JUST_BEFORE_10S (999U) /* 9.99 秒 */
#define MOVING_SPEED_KMH (5U)  /* 走行中とみなす、いちばん遅い車速 */
#define NOT_WRITTEN (0xFFU)    /* どの名前の値とも違う値 */

static bool RequestPending;
static KeyRequest_t RequestValue;
static DoorState_t Door;
static Std_ReturnType DoorResult;
static LockCommand_t Lock;
static uint32_t LockWrites;
static FaultState_t FaultOut;
static uint32_t FaultWrites;
static VehicleSpeed_t Speed;
static Std_ReturnType SpeedResult;
static uint32_t SpeedReads;
static UnlockDenied_t Denied;
static uint32_t DeniedCount;
static VehicleMotion_t Motion;
static uint32_t MotionWrites;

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

Std_ReturnType Rte_Read_SmartUnlock_VehicleSpeed(VehicleSpeed_t *value)
{
    *value = Speed;
    SpeedReads++;
    return SpeedResult;
}

Std_ReturnType Rte_Send_SmartUnlock_UnlockDenied(UnlockDenied_t value)
{
    Denied = value;
    DeniedCount++;
    return E_OK;
}

Std_ReturnType Rte_Write_SmartUnlock_VehicleMotion(VehicleMotion_t value)
{
    Motion = value;
    MotionWrites++;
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
    Lock = NOT_WRITTEN;
    LockWrites = 0U;
    FaultOut = FAULTSTATE_NONE;
    FaultWrites = 0U;
    Speed = 0U;
    SpeedResult = E_OK;
    SpeedReads = 0U;
    Denied = 0U;
    DeniedCount = 0U;
    Motion = NOT_WRITTEN;
    MotionWrites = 0U;
}

void tearDown(void)
{
}

static void SWR002_starts_locked(void)
{
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(1U, LockWrites);
}

static void SWR002_does_not_lock_open_or_unknown_door_at_start(void)
{
    Door = DOORSTATE_UNKNOWN;
    Steps(LONG_WHILE);
    Door = DOORSTATE_OPEN;
    Steps(LONG_WHILE);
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
    Steps(LONG_WHILE);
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
    Steps(JUST_BEFORE_10S);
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
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR004_door_open_wins_at_exactly_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    Door = DOORSTATE_OPEN;
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR004_unlock_with_door_already_open_never_relocks(void)
{
    Steps(1U);
    Door = DOORSTATE_OPEN;
    RequestUnlock();
    Door = DOORSTATE_CLOSED;
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR005_second_request_restarts_10s(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(900U);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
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
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, FaultOut);
    TEST_ASSERT_EQUAL_UINT32(1U, FaultWrites);
}

static void SWR006_read_failure_is_treated_as_unknown(void)
{
    Steps(1U);
    RequestUnlock();
    DoorResult = E_NOT_OK;
    Steps(LONG_WHILE);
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

/* 5 km/h という境目は、設定から読まずに書く */
static void SWR043_threshold(void)
{
    const uint8_t slow[] = {0U, 1U, 4U};
    const uint8_t fast[] = {5U, 6U, 250U};

    for (uint32_t i = 0U; i < sizeof(slow); i++)
    {
        setUp();
        Steps(1U);
        Speed = slow[i];
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
        TEST_ASSERT_EQUAL_UINT32(0U, DeniedCount);
    }
    for (uint32_t i = 0U; i < sizeof(fast); i++)
    {
        setUp();
        Steps(1U);
        Speed = fast[i];
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
        TEST_ASSERT_EQUAL_UINT32(1U, DeniedCount);
        TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_MOVING, Denied);
    }
}

/* 要求がない周期にも、要求を断る周期にも知らせる。5 km/h は、設定から読まずに書く */
static void SWR036_reports_motion_every_step(void)
{
    static const uint8_t speeds[] = {0U, 4U, 5U, 250U, VEHICLESPEED_UNKNOWN, 0U};
    static const uint8_t motions[] = {VEHICLEMOTION_STOPPED, VEHICLEMOTION_STOPPED, VEHICLEMOTION_MOVING,
                                      VEHICLEMOTION_MOVING,  VEHICLEMOTION_UNKNOWN, VEHICLEMOTION_STOPPED};

    for (uint32_t i = 0U; i < sizeof(speeds); i++)
    {
        Speed = speeds[i];
        Steps(1U);
        TEST_ASSERT_EQUAL_UINT8(motions[i], Motion);
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT8(motions[i], Motion);
        TEST_ASSERT_EQUAL_UINT32((i + 1U) * 2U, MotionWrites);
    }
    SpeedResult = E_NOT_OK; /* 読めないときは、置かれた値を信じない */
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(VEHICLEMOTION_UNKNOWN, Motion);
}

static void SWR043_unknown_speed_is_denied(void)
{
    Steps(1U);
    Speed = VEHICLESPEED_UNKNOWN;
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    TEST_ASSERT_EQUAL_UINT32(1U, DeniedCount);
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, Denied);
    Speed = 0U;
    SpeedResult = E_NOT_OK; /* 読めないときは、置かれた値を信じない */
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    TEST_ASSERT_EQUAL_UINT32(2U, DeniedCount);
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, Denied);
}

static void SWR043_each_denial_is_reported(void)
{
    Steps(1U);
    Speed = MOVING_SPEED_KMH;
    RequestUnlock();
    Steps(100U); /* 要求がない間は出さない */
    TEST_ASSERT_EQUAL_UINT32(1U, DeniedCount);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT32(2U, DeniedCount);
}

static void SWR043_denied_request_changes_nothing(void)
{
    const State states[] = {STATE_INIT, STATE_LOCKED, STATE_WAITING, STATE_HOLD};

    for (uint32_t i = 0U; i < (sizeof(states) / sizeof(states[0])); i++)
    {
        setUp();
        Door = DOORSTATE_OPEN;
        if (states[i] == STATE_WAITING)
        {
            Door = DOORSTATE_CLOSED;
        }
        Current = states[i];
        Speed = MOVING_SPEED_KMH;
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT32(states[i], Current);
        TEST_ASSERT_EQUAL_UINT32(0U, LockWrites);
        TEST_ASSERT_EQUAL_UINT32(1U, DeniedCount);
    }
}

static void SWR043_denied_request_keeps_timer(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(900U);
    Speed = MOVING_SPEED_KMH;
    RequestUnlock();
    Steps(98U); /* 9.99 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR043_denied_request_is_dropped(void)
{
    Steps(1U);
    Speed = MOVING_SPEED_KMH;
    RequestUnlock();
    Speed = 0U;
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

/* 断った要求は「要求がない」のと同じ。同じ周期の、ほかの処理を飛ばさない */
static void SWR043_denied_request_does_not_skip_relock(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    Speed = MOVING_SPEED_KMH;
    RequestUnlock(); /* 10.00 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR043_denied_request_does_not_skip_door_open(void)
{
    Steps(1U);
    RequestUnlock();
    Steps(500U);
    Speed = MOVING_SPEED_KMH;
    Door = DOORSTATE_OPEN;
    RequestUnlock();
    Door = DOORSTATE_CLOSED;
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
}

static void SWR043_denied_request_does_not_skip_first_lock(void)
{
    Speed = MOVING_SPEED_KMH;
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
}

static void SWR043_moving_does_not_affect_relock(void)
{
    Steps(1U);
    RequestUnlock();
    Speed = 100U;
    Steps(JUST_BEFORE_10S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    Steps(1U);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Lock);
    Speed = 0U;
    RequestUnlock();
    Speed = 100U;
    Door = DOORSTATE_OPEN;
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Lock);
    TEST_ASSERT_EQUAL_UINT32(0U, DeniedCount);
}

/* RTE は、読まれたときに古い値を書き換える。要求がない周期も読まないと、時計が一周したときに生き返る */
static void SWR042_speed_is_read_every_step(void)
{
    Steps(100U);
    TEST_ASSERT_EQUAL_UINT32(100U, SpeedReads);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT32(101U, SpeedReads);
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
        RUN_TEST(SWR043_threshold);
        RUN_TEST(SWR036_reports_motion_every_step);
        RUN_TEST(SWR043_unknown_speed_is_denied);
        RUN_TEST(SWR043_each_denial_is_reported);
        RUN_TEST(SWR043_denied_request_changes_nothing);
        RUN_TEST(SWR043_denied_request_keeps_timer);
        RUN_TEST(SWR043_denied_request_is_dropped);
        RUN_TEST(SWR043_denied_request_does_not_skip_relock);
        RUN_TEST(SWR043_denied_request_does_not_skip_door_open);
        RUN_TEST(SWR043_denied_request_does_not_skip_first_lock);
        RUN_TEST(SWR043_moving_does_not_affect_relock);
        RUN_TEST(SWR042_speed_is_read_every_step);
    }
    return UNITY_END();
}

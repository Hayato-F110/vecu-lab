/* スマートアンロックの SWC の単体テスト（再施錠）。RTE の代役は unlock_rte.h。1回の Step を 10 ms とみなす。
 * 名前の SWR-xxx は docs/standard/02-requirements.md の要求。車速は test_smart_unlock_speed.c */
#include "Rte.h"
#include "lock_check_reset.h"
#include "unity.h"
#include "unlock_period.h" /* SmartUnlock.c より先。後だと、10秒の回数が替わらない */
#include "unlock_rte.h"

/* 中の状態をテストごとに戻すため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define LONG_WHILE (5000U)     /* 50 秒。再施錠の10秒を、大きく超える */
#define JUST_BEFORE_10S (999U) /* 9.99 秒 */
#define STEP_ONE (1U)          /* 1周期（10 ms） */
#define STEPS_5_S (500U)
#define STEPS_9_S (900U)
#define STEPS_10_S (1000U)
#define OVER_10S (1001U)
#define WRITTEN_PERIOD_MS (10U)
#define DOORS (3U)
#define CLOSED_OR_UNKNOWN (2U)

static void SWR002_first_state_is_hold(void);
static void SWR002_start_never_moves_lock(void);
static void SWR002_first_request_after_start(void);
static void SWR002_open_after_first_request_stops_timer(void);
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

static uint8_t SawFirstState;
static State FirstState; /* 本物の、初めの値。テストが書き換える前に覚える */

void setUp(void)
{
    if (SawFirstState == FALSE)
    {
        FirstState = Current;
        SawFirstState = TRUE;
    }
    else
    {
        /* もう覚えた */
    }
    Current = STATE_HOLD;
    ElapsedTicks = 0U;
    Fault = FAULTSTATE_NONE;
    SpeedLost = FAULTSTATE_NONE;
    SpeedWaitedCount = 0U;
    LockCheck_Reset();
    Fake_Reset();
}

void tearDown(void)
{
}

/* 起動の直後は「解錠のまま」と同じ。自動では施錠しない */
static void SWR002_first_state_is_hold(void)
{
    TEST_ASSERT_EQUAL_UINT8(STATE_HOLD, FirstState);
}

/* 閉・開・分からないのどれでも、あとで閉まっても、錠を動かさない */
static void SWR002_start_never_moves_lock(void)
{
    static const DoorState_t doors[DOORS] = {DOORSTATE_CLOSED, DOORSTATE_OPEN, DOORSTATE_UNKNOWN};
    uint32_t i;
    FaultState_t expected;

    for (i = 0U; i < DOORS; i++)
    {
        setUp();
        expected = FAULTSTATE_NONE;
        if (doors[i] == DOORSTATE_UNKNOWN)
        {
            expected = FAULTSTATE_ACTIVE;
        }
        else
        {
            /* 開閉が分かる */
        }
        Fake_SetDoor(doors[i]);
        Steps(OVER_10S);
        if (expected == FAULTSTATE_ACTIVE)
        {
            TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_Fault());
        }
        else
        {
            TEST_ASSERT_EQUAL_UINT32(0U, Fake_FaultWrites());
        }
        Fake_SetDoor(DOORSTATE_CLOSED);
        Steps(OVER_10S);
        TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
    }
}

/* 起動して最初の周期の要求でも、ドアが閉か分からないなら、10秒を数えて施錠する */
static void SWR002_first_request_after_start(void)
{
    static const DoorState_t doors[CLOSED_OR_UNKNOWN] = {DOORSTATE_CLOSED, DOORSTATE_UNKNOWN};
    uint32_t i;

    for (i = 0U; i < CLOSED_OR_UNKNOWN; i++)
    {
        setUp();
        Fake_SetDoor(doors[i]);
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
        Fake_SetDoor(DOORSTATE_CLOSED); /* 分からないままなら、10秒たっても施錠しない（SWR-006） */
        Steps(JUST_BEFORE_10S);
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
        Steps(STEP_ONE);
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    }
}

static void SWR002_open_after_first_request_stops_timer(void)
{
    Fake_SetDoor(DOORSTATE_OPEN);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR002_unlocks_on_request(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR002_ignores_request_none(void)
{
    Steps(STEP_ONE);
    SendRequest(KEYREQUEST_NONE);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
}

static void SWR003_relocks_exactly_at_10s(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(STEP_ONE); /* 10.00 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR003_10s_does_not_depend_on_period(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(BEFORE_10S_AT_PERIOD);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR004_door_open_stops_timer_and_close_does_not_relock(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(STEPS_5_S);
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(STEP_ONE);
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR004_door_open_wins_at_exactly_10s(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR004_unlock_with_door_already_open_never_relocks(void)
{
    Steps(STEP_ONE);
    Fake_SetDoor(DOORSTATE_OPEN);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR005_second_request_restarts_10s(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(STEPS_9_S);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR005_request_after_hold_starts_timer_again(void)
{
    Steps(STEP_ONE);
    Fake_SetDoor(DOORSTATE_OPEN);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_CLOSED);
    RequestUnlock();
    Steps(STEPS_10_S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR006_unknown_door_is_not_relocked_and_is_reported(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_UNKNOWN);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_Fault());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_FaultWrites());
}

static void SWR006_read_failure_is_treated_as_unknown(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Fake_SetDoorResult(E_NOT_OK);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_Fault());
}

static void SWR006_fault_clears_and_timer_still_relocks_when_door_known_again(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_UNKNOWN);
    Steps(STEPS_5_S);
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(STEPS_5_S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_Fault());
}

int main(void)
{
    int failed;
    uint32_t period;

    UNITY_BEGIN();
    RUN_TEST(SWR003_10s_does_not_depend_on_period);
    /* ほかのテストは、1回の Step を 10 ms とみなして書いてある */
    period = TEST_STEP_PERIOD_MS;
    if (period == WRITTEN_PERIOD_MS)
    {
        RUN_TEST(SWR002_first_state_is_hold);
        RUN_TEST(SWR002_start_never_moves_lock);
        RUN_TEST(SWR002_first_request_after_start);
        RUN_TEST(SWR002_open_after_first_request_stops_timer);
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

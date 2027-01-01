/* スマートアンロックの SWC の単体テスト（車速と、断った要求）。RTE の代役は unlock_rte.h。1回の Step を 10 ms
 * とみなす */
#include "Rte.h"
#include "unity.h"
#include "unlock_rte.h"

/* 中の状態をテストごとに戻すため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define LONG_WHILE (5000U)     /* 50 秒。再施錠の10秒を、大きく超える */
#define JUST_BEFORE_10S (999U) /* 9.99 秒 */
#define MOVING_SPEED_KMH (5U)  /* 走行中とみなす、いちばん遅い車速 */
#define EDGES (3U)
#define SPEEDS (6U)
#define STATES (4U)
#define STEP_ONE (1U) /* 1周期（10 ms） */
#define STEPS_980_MS (98U)
#define STEPS_1_S (100U)
#define STEPS_5_S (500U)
#define STEPS_9_S (900U)
#define SPEED_ZERO (0U)
#define SPEED_FAST (100U) /* 走行中の車速 */

static void SWR043_threshold(void);
static void SWR036_reports_motion_every_step(void);
static void SWR043_unknown_speed_is_denied(void);
static void SWR043_each_denial_is_reported(void);
static void SWR043_denied_request_changes_nothing(void);
static void SWR043_denied_request_keeps_timer(void);
static void SWR043_denied_request_is_dropped(void);
static void SWR043_denied_request_does_not_skip_relock(void);
static void SWR043_denied_request_does_not_skip_door_open(void);
static void SWR043_denied_request_does_not_skip_first_lock(void);
static void SWR043_moving_does_not_affect_relock(void);
static void SWR042_speed_is_read_every_step(void);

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

/* 5 km/h という境目は、設定から読まずに書く */
static void SWR043_threshold(void)
{
    uint32_t i;
    static const uint8_t slow[EDGES] = {0U, 1U, 4U};
    static const uint8_t fast[EDGES] = {5U, 6U, 250U};

    for (i = 0U; i < EDGES; i++)
    {
        setUp();
        Steps(STEP_ONE);
        Fake_SetSpeed(slow[i]);
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
        TEST_ASSERT_EQUAL_UINT32(0U, Fake_DeniedCount());
    }
    for (i = 0U; i < EDGES; i++)
    {
        setUp();
        Steps(STEP_ONE);
        Fake_SetSpeed(fast[i]);
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
        TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
        TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_MOVING, Fake_Denied());
    }
}

/* 要求がない周期にも、要求を断る周期にも知らせる。5 km/h は、設定から読まずに書く */
static void SWR036_reports_motion_every_step(void)
{
    uint32_t i;
    static const uint8_t speeds[SPEEDS] = {0U, 4U, 5U, 250U, VEHICLESPEED_UNKNOWN, 0U};
    static const uint8_t motions[SPEEDS] = {VEHICLEMOTION_STOPPED, VEHICLEMOTION_STOPPED,
                                            VEHICLEMOTION_MOVING,  VEHICLEMOTION_MOVING,
                                            VEHICLEMOTION_UNKNOWN, VEHICLEMOTION_STOPPED};

    for (i = 0U; i < SPEEDS; i++)
    {
        Fake_SetSpeed(speeds[i]);
        Steps(STEP_ONE);
        TEST_ASSERT_EQUAL_UINT8(motions[i], Fake_Motion());
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT8(motions[i], Fake_Motion());
        TEST_ASSERT_EQUAL_UINT32((i + 1U) * 2U, Fake_MotionWrites());
    }
    Fake_SetSpeedResult(E_NOT_OK); /* 読めないときは、置かれた値を信じない */
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(VEHICLEMOTION_UNKNOWN, Fake_Motion());
}

static void SWR043_unknown_speed_is_denied(void)
{
    Steps(STEP_ONE);
    Fake_SetSpeed(VEHICLESPEED_UNKNOWN);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, Fake_Denied());
    Fake_SetSpeed(SPEED_ZERO);
    Fake_SetSpeedResult(E_NOT_OK); /* 読めないときは、置かれた値を信じない */
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(2U, Fake_DeniedCount());
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, Fake_Denied());
}

static void SWR043_each_denial_is_reported(void)
{
    Steps(STEP_ONE);
    Fake_SetSpeed(MOVING_SPEED_KMH);
    RequestUnlock();
    Steps(STEPS_1_S); /* 要求がない間は出さない */
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT32(2U, Fake_DeniedCount());
}

static void SWR043_denied_request_changes_nothing(void)
{
    uint32_t i;
    static const State states[STATES] = {STATE_INIT, STATE_LOCKED, STATE_WAITING, STATE_HOLD};

    for (i = 0U; i < STATES; i++)
    {
        setUp();
        Fake_SetDoor(DOORSTATE_OPEN);
        if (states[i] == STATE_WAITING)
        {
            Fake_SetDoor(DOORSTATE_CLOSED);
        }
        else
        {
            /* ほかの状態は、ドアが開いていてもよい */
        }
        Current = states[i];
        Fake_SetSpeed(MOVING_SPEED_KMH);
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT32(states[i], Current);
        TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
        TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
    }
}

static void SWR043_denied_request_keeps_timer(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(STEPS_9_S);
    Fake_SetSpeed(MOVING_SPEED_KMH);
    RequestUnlock();
    Steps(STEPS_980_MS); /* 9.99 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR043_denied_request_is_dropped(void)
{
    Steps(STEP_ONE);
    Fake_SetSpeed(MOVING_SPEED_KMH);
    RequestUnlock();
    Fake_SetSpeed(SPEED_ZERO);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

/* 断った要求は「要求がない」のと同じ。同じ周期の、ほかの処理を飛ばさない */
static void SWR043_denied_request_does_not_skip_relock(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(JUST_BEFORE_10S);
    Fake_SetSpeed(MOVING_SPEED_KMH);
    RequestUnlock(); /* 10.00 秒 */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR043_denied_request_does_not_skip_door_open(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(STEPS_5_S);
    Fake_SetSpeed(MOVING_SPEED_KMH);
    Fake_SetDoor(DOORSTATE_OPEN);
    RequestUnlock();
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void SWR043_denied_request_does_not_skip_first_lock(void)
{
    Fake_SetSpeed(MOVING_SPEED_KMH);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void SWR043_moving_does_not_affect_relock(void)
{
    Steps(STEP_ONE);
    RequestUnlock();
    Fake_SetSpeed(SPEED_FAST);
    Steps(JUST_BEFORE_10S);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    Fake_SetSpeed(SPEED_ZERO);
    RequestUnlock();
    Fake_SetSpeed(SPEED_FAST);
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_DeniedCount());
}

/* RTE は、読まれたときに古い値を書き換える。要求がない周期も読まないと、時計が一周したときに生き返る */
static void SWR042_speed_is_read_every_step(void)
{
    Steps(STEPS_1_S);
    TEST_ASSERT_EQUAL_UINT32(100U, Fake_SpeedReads());
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT32(101U, Fake_SpeedReads());
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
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
    failed = UNITY_END();
    return failed;
}

/* スマートアンロックの SWC の単体テスト（車速と、断った要求）。RTE の代役は unlock_rte.h。1回の Step を 10 ms
 * とみなす */
#include "Rte.h"
#include "lock_check_reset.h"
#include "unity.h"
#include "unlock_rte.h"

/* 中の状態をテストごとに戻すため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define LONG_WHILE (5000U)     /* 50 秒。再施錠の10秒を、大きく超える */
#define JUST_BEFORE_10S (999U) /* 9.99 秒 */
#define MOVING_SPEED_KMH (5U)  /* 走行中とみなす、いちばん遅い車速 */
#define EDGES (3U)
#define SPEEDS (6U)
#define STATES (3U)
#define BAD_SPEEDS (2U) /* 断る車速の数 */
#define STEP_ONE (1U)   /* 1周期（10 ms） */
#define STEPS_980_MS (98U)
#define STEPS_990_MS (99U)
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
static void SWR043_denied_at_start_moves_nothing(void);
static void SWR043_moving_does_not_affect_relock(void);
static void SWR042_speed_is_read_every_step(void);
static void SWR051_lost_is_told_once_and_cleared(void);
static void SWR051_start_is_waited_for_1s(void);
static void SWR051_wait_is_only_before_first_arrival(void);

void setUp(void)
{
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
        TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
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
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, Fake_Denied());
    Fake_SetSpeed(SPEED_ZERO);
    Fake_SetSpeedResult(E_NOT_OK); /* 読めないときは、置かれた値を信じない */
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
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
    static const State states[STATES] = {STATE_LOCKED, STATE_WAITING, STATE_HOLD};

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
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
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

/* 起動して最初の周期に、走行中・車速が分からない。錠も状態もタイマーも変えない */
static void SWR043_denied_at_start_moves_nothing(void)
{
    static const VehicleSpeed_t speeds[BAD_SPEEDS] = {MOVING_SPEED_KMH, VEHICLESPEED_UNKNOWN};
    uint32_t i;

    for (i = 0U; i < BAD_SPEEDS; i++)
    {
        setUp();
        Fake_SetSpeed(speeds[i]);
        RequestUnlock();
        TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
        Steps(LONG_WHILE);
        TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockWrites());
        TEST_ASSERT_EQUAL_UINT8(STATE_HOLD, Current);
        TEST_ASSERT_EQUAL_UINT32(0U, ElapsedTicks);
    }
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

/* 前は届いていた車速が途切れたら、その周期に1回だけ知らせ、戻ったら1回だけ消す */
static void SWR051_lost_is_told_once_and_cleared(void)
{
    Steps(STEPS_1_S);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_SpeedLostWrites());
    Fake_SetSpeed(VEHICLESPEED_UNKNOWN);
    Steps(STEPS_5_S); /* 「分からない」が届いているのは、届かないのとは違う */
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_SpeedLostWrites());
    Fake_SetSpeedResult(RTE_E_MAX_AGE_EXCEEDED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_SpeedLost());
    Steps(STEPS_5_S);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_SpeedLostWrites());
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, Fake_Denied());
    Fake_SetSpeedResult(E_OK);
    Fake_SetSpeed(SPEED_ZERO);
    Steps(STEPS_5_S);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_SpeedLost());
    TEST_ASSERT_EQUAL_UINT32(2U, Fake_SpeedLostWrites());
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_FaultWrites()); /* ドアの故障と取り違えない */
}

/* 2つの ECU の起動の差を、故障と呼ばない。1000 ms は、設定から読まずに書く */
static void SWR051_start_is_waited_for_1s(void)
{
    Fake_SetSpeed(VEHICLESPEED_UNKNOWN);
    Fake_SetSpeedResult(RTE_E_NEVER_RECEIVED);
    Steps(STEPS_990_MS);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_SpeedLostWrites());
    RequestUnlock(); /* 1000 ms。待っている間も、断る */
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_SPEED_UNKNOWN, Fake_Denied());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_SpeedLost());
    Steps(STEPS_5_S);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_SpeedLostWrites());
    Fake_SetSpeedResult(E_OK);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_SpeedLost());
}

/* 1回でも届いたあとは、起動の猶予を使わない */
static void SWR051_wait_is_only_before_first_arrival(void)
{
    Fake_SetSpeedResult(RTE_E_NEVER_RECEIVED);
    Steps(STEP_ONE);
    Fake_SetSpeedResult(E_OK);
    Steps(STEP_ONE);
    Fake_SetSpeedResult(RTE_E_MAX_AGE_EXCEEDED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_SpeedLost());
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
    RUN_TEST(SWR043_denied_at_start_moves_nothing);
    RUN_TEST(SWR043_moving_does_not_affect_relock);
    RUN_TEST(SWR042_speed_is_read_every_step);
    RUN_TEST(SWR051_lost_is_told_once_and_cleared);
    RUN_TEST(SWR051_start_is_waited_for_1s);
    RUN_TEST(SWR051_wait_is_only_before_first_arrival);
    failed = UNITY_END();
    return failed;
}

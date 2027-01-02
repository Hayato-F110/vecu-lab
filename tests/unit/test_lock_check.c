/* 錠が動いたかの確かめと、出し直し（SWR-052〜SWR-054）の単体テスト。RTE の代役は unlock_rte.h。
 * 時間は周期の回数で数える。同じテストを、20 ms の周期でも作る（unlock_period.h） */
#include "Rte.h"
#include "lock_check_reset.h"
#include "unity.h"
#include "unlock_period.h" /* SmartUnlock.c より先。後だと、回数が替わらない */
#include "unlock_rte.h"

/* 中の状態を見るため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define NO_STEPS (0U)
#define STEP_ONE (1U)
#define FEW_STEPS (5U)
#define LONG_WHILE (5000U)
#define TRIES (3U) /* 設定から読まずに書く */
#define MOVING (5U)
#define STOPPED (0U)
#define UNSAFE_DOORS (2U)
#define AFTER_TWO_TRIES (2U)
#define STEPS_SINCE_REQUEST (2U) /* 要求から、錠が動き終わるまで */
#define LOCK_AND_THREE_UNLOCKS (4U)

static void Settle(void);
static void StartLocked(void);
static void StartStuckLock(void);
static void StartStuckUnlock(void);
static void ExpectGivenUpLock(void);
static void ExpectRelocksAfterLateMoves(void);
static void ExpectUnsafeDoorStopsLock(uint32_t steps);
static void ExpectSpeedStopsUnlock(VehicleSpeed_t speed, uint32_t steps, UnlockDenied_t reason);
static void LockCheck_retries_at_300ms(void);
static void LockCheck_stops_when_moved(void);
static void LockCheck_lock_is_judged_again_during_wait(void);
static void LockCheck_lock_is_judged_again_at_300ms(void);
static void LockCheck_unlock_is_judged_again_during_wait(void);
static void LockCheck_unlock_is_judged_again_at_300ms(void);
static void LockCheck_unlock_retry_keeps_hold(void);
static void LockCheck_moved_back_while_checking_lock(void);
static void LockCheck_moved_back_while_checking_unlock(void);
static void LockCheck_stops_after_three_locks(void);
static void LockCheck_stops_after_three_unlocks(void);
static void LockCheck_10s_starts_at_last_unlock(void);
static void LockCheck_unknown_lock_is_sent_three_times(void);
static void LockCheck_unknown_unlock_is_sent_three_times(void);
static void LockCheck_fault_waits_200ms_at_start(void);
static void LockCheck_fault_causes_are_cleared_separately(void);
static void LockCheck_fault_is_not_cleared_without_moving(void);
static void LockCheck_moved_by_hand_changes_only_state(void);
static void LockCheck_moved_by_hand_through_unknown(void);
static void LockCheck_moved_by_hand_before_first_lock(void);
static void LockCheck_moved_by_hand_when_locking(void);
static void LockCheck_request_while_checking_starts_again(void);
static void LockCheck_request_while_checking_denied(void);
static void LockCheck_request_before_lock_moves(void);
static void LockCheck_two_requests_before_lock_moves(void);
static void LockCheck_unlock_is_sent_again_when_old_lock_wins(void);
static void LockCheck_moved_by_hand_after_interrupted_lock(void);
static void LockCheck_read_failure_is_unknown(void);

void setUp(void)
{
    Current = STATE_INIT;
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

/* 前の指示の確かめを終わらせる */
static void Settle(void)
{
    Steps(FEW_STEPS);
}

static void StartLocked(void)
{
    Steps(STEP_ONE);
    Settle();
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
}

/* 起動の施錠の1回目を出した所。錠は「解錠」で止まっている */
static void StartStuckLock(void)
{
    Fake_StopLock();
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
}

/* 解錠の1回目を出した所。錠は「施錠」で止まっている。指示は、施錠と合わせて2回 */
static void StartStuckUnlock(void)
{
    StartLocked();
    Fake_StopLock();
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
}

/* 施錠を出し直さず、「解錠のまま」にした。最後に、正規の要求で解錠できる */
static void ExpectGivenUpLock(void)
{
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_LockFault());
    Fake_RepairLock();
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

/* 1回目の施錠から steps のあと、1周期だけドアが「閉」でなければ、出し直さない */
static void ExpectUnsafeDoorStopsLock(uint32_t steps)
{
    static const DoorState_t doors[UNSAFE_DOORS] = {DOORSTATE_OPEN, DOORSTATE_UNKNOWN};
    uint32_t i;

    for (i = 0U; i < UNSAFE_DOORS; i++)
    {
        setUp();
        StartStuckLock();
        Steps(steps);
        Fake_SetDoor(doors[i]);
        Steps(STEP_ONE);
        Fake_SetDoor(DOORSTATE_CLOSED);
        ExpectGivenUpLock();
    }
}

/* 1回目の解錠から steps のあと、1周期だけ停車中でなければ、出し直さず、理由を1回だけ出す。
 * 1回目から10秒で施錠する */
static void ExpectSpeedStopsUnlock(VehicleSpeed_t speed, uint32_t steps, UnlockDenied_t reason)
{
    uint32_t left;

    left = TO_STEP_BEFORE_RELOCK - steps;
    setUp();
    StartStuckUnlock();
    Steps(steps);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_DeniedCount());
    Fake_SetSpeed(speed);
    Steps(STEP_ONE);
    Fake_SetSpeed(STOPPED);
    Steps(left);
    TEST_ASSERT_EQUAL_UINT8(reason, Fake_Denied());
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
}

static void LockCheck_retries_at_300ms(void)
{
    StartStuckLock();
    Steps(BEFORE_CHECK);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
}

static void LockCheck_stops_when_moved(void)
{
    StartStuckLock();
    Steps(BEFORE_CHECK);
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockFaultWrites());
}

static void LockCheck_lock_is_judged_again_during_wait(void)
{
    ExpectUnsafeDoorStopsLock(FEW_STEPS);
}

static void LockCheck_lock_is_judged_again_at_300ms(void)
{
    ExpectUnsafeDoorStopsLock(BEFORE_CHECK);
}

static void LockCheck_unlock_is_judged_again_during_wait(void)
{
    ExpectSpeedStopsUnlock(MOVING, NO_STEPS, UNLOCKDENIED_MOVING);
    ExpectSpeedStopsUnlock(VEHICLESPEED_UNKNOWN, NO_STEPS, UNLOCKDENIED_SPEED_UNKNOWN);
}

static void LockCheck_unlock_is_judged_again_at_300ms(void)
{
    ExpectSpeedStopsUnlock(MOVING, BEFORE_CHECK, UNLOCKDENIED_MOVING);
    ExpectSpeedStopsUnlock(VEHICLESPEED_UNKNOWN, BEFORE_CHECK, UNLOCKDENIED_SPEED_UNKNOWN);
}

/* 出し直した周期に状態も決め直すと、閉めたドアを10秒後に施錠する（SWR-004 に反する） */
static void LockCheck_unlock_retry_keeps_hold(void)
{
    StartStuckUnlock();
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(STEP_ONE);
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(LOCK_AND_THREE_UNLOCKS, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    setUp();
    StartLocked();
    Fake_StopLock();
    Fake_SetDoor(DOORSTATE_OPEN);
    RequestUnlock();
    Steps(CHECK_AT_PERIOD);
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(LOCK_AND_THREE_UNLOCKS, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
}

static void LockCheck_moved_back_while_checking_lock(void)
{
    Steps(STEP_ONE);
    Settle();
    Fake_SetLockState(LOCKSTATE_UNLOCKED); /* 300 ms より前に、中の人が手で開けた */
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current);
}

static void LockCheck_moved_back_while_checking_unlock(void)
{
    StartLocked();
    RequestUnlock();
    Settle();
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_DeniedCount());
}

/* 3回のあとは、最後に出した周期から10秒ごとに1回だけ */
static void LockCheck_stops_after_three_locks(void)
{
    uint32_t i;
    uint32_t writes;

    StartStuckLock();
    Steps(TWO_CHECKS);
    TEST_ASSERT_EQUAL_UINT32(TRIES, Fake_LockWrites());
    Steps(BEFORE_CHECK);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_LockFault());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
    Steps(CHECK_TO_BEFORE_RELOCK);
    for (i = 0U; i < TRIES; i++)
    {
        writes = TRIES + i;
        TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
        Steps(STEP_ONE);
        writes = writes + 1U;
        TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
        Steps(BEFORE_10S_AT_PERIOD);
    }
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockFaultWrites());
}

static void LockCheck_stops_after_three_unlocks(void)
{
    StartStuckUnlock();
    Steps(BEFORE_THREE_CHECKS);
    TEST_ASSERT_EQUAL_UINT32(LOCK_AND_THREE_UNLOCKS, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_DeniedCount());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_LOCK_STUCK, Fake_Denied());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
    Fake_SetLockState(LOCKSTATE_UNLOCKED); /* 書けた解錠の指示が、あとで読まれた */
    Steps(CHECK_TO_BEFORE_RELOCK);
    TEST_ASSERT_EQUAL_UINT32(LOCK_AND_THREE_UNLOCKS, Fake_LockWrites());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_DeniedCount());
}

static void LockCheck_10s_starts_at_last_unlock(void)
{
    StartStuckUnlock();
    Steps(BEFORE_CHECK);
    Fake_RepairLock();
    Steps(RELOCK_AT_PERIOD);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void LockCheck_unknown_lock_is_sent_three_times(void)
{
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    StartStuckLock();
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(TRIES, Fake_LockWrites());
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
}

static void LockCheck_unknown_unlock_is_sent_three_times(void)
{
    StartLocked();
    Fake_StopLock();
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    RequestUnlock();
    Steps(TWO_CHECKS_AND_BEFORE_RELOCK);
    TEST_ASSERT_EQUAL_UINT32(LOCK_AND_THREE_UNLOCKS, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_DeniedCount());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

static void LockCheck_fault_waits_200ms_at_start(void)
{
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    Fake_StopLock();
    Steps(BEFORE_START);
    TEST_ASSERT_EQUAL_UINT32(0U, Fake_LockFaultWrites());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_LockFault());
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockFaultWrites()); /* 変わったときだけ */
}

static void LockCheck_fault_causes_are_cleared_separately(void)
{
    StartStuckLock();
    Steps(THREE_CHECKS);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    Settle();
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Settle();
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault()); /* 分かるようになっただけでは消えない */
    Fake_RepairLock();
    Steps(RELOCK_AT_PERIOD);
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_LockFault());
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
}

/* 解錠できなかった錠は、もう「施錠」なので、10秒の施錠は動いたことの証拠にならない */
static void LockCheck_fault_is_not_cleared_without_moving(void)
{
    StartStuckUnlock();
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
    Fake_RepairLock();
    RequestUnlock();
    Settle();
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_LockFault());
}

static void LockCheck_moved_by_hand_changes_only_state(void)
{
    StartLocked();
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current); /* 施錠 → 解錠のまま */
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current); /* 解錠のまま → 施錠 */
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
    RequestUnlock();
    Steps(CHECK_AT_PERIOD);
    TEST_ASSERT_EQUAL_INT(STATE_WAITING, Current);
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current); /* 待ち → 施錠 */
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
}

static void LockCheck_moved_by_hand_through_unknown(void)
{
    StartLocked();
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current);
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
}

static void LockCheck_moved_by_hand_before_first_lock(void)
{
    static const DoorState_t doors[UNSAFE_DOORS] = {DOORSTATE_OPEN, DOORSTATE_UNKNOWN};
    uint32_t i;

    for (i = 0U; i < UNSAFE_DOORS; i++)
    {
        setUp();
        Fake_SetDoor(doors[i]);
        Settle();
        Fake_SetLockState(LOCKSTATE_LOCKED);
        Settle();
        Fake_SetLockState(LOCKSTATE_UNLOCKED);
        Settle();
        TEST_ASSERT_EQUAL_INT(STATE_INIT, Current);
        Fake_SetDoor(DOORSTATE_CLOSED);
        Steps(STEP_ONE);
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    }
}

/* 施錠の指示を出す周期に手で開けても、状態は「施錠」。出した指示と食い違わない */
static void LockCheck_moved_by_hand_when_locking(void)
{
    StartStuckUnlock();
    Steps(TWO_CHECKS_AND_BEFORE_RELOCK);
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
}

static void LockCheck_request_while_checking_starts_again(void)
{
    StartStuckLock();
    Steps(BEFORE_CHECK);
    Fake_SetLockState(LOCKSTATE_LOCKED); /* 施錠の確かめが終わる周期に、要求が届く */
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(THREE_CHECKS);
    TEST_ASSERT_EQUAL_UINT32(LOCK_AND_THREE_UNLOCKS, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_LOCK_STUCK, Fake_Denied());
    setUp();
    StartStuckLock();
    Steps(BEFORE_CHECK);
    RequestUnlock(); /* 施錠を出し直す周期に、要求が届く */
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
}

static void LockCheck_request_while_checking_denied(void)
{
    StartStuckLock();
    Settle();
    Fake_SetSpeed(MOVING);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_MOVING, Fake_Denied());
    Steps(FEW_STEPS_TO_BEFORE_CHECK);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
}

/* 前の施錠と、そのあとの解錠の指示のとおりに、錠が遅れて動く。手で動かしたとみなさず、10秒で施錠する */
static void ExpectRelocksAfterLateMoves(void)
{
    uint32_t writes;

    writes = Fake_LockWrites();
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(STEP_ONE);
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(BEFORE_10S_AT_PERIOD - STEPS_SINCE_REQUEST);
    TEST_ASSERT_EQUAL_INT(STATE_WAITING, Current);
    TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_NONE, Fake_LockFault());
    Fake_RepairLock();
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
}

/* 施錠を指示し、錠が動く前に解錠を頼む。錠の状態は、まだ「解錠」のまま */
static void LockCheck_request_before_lock_moves(void)
{
    StartStuckLock();
    RequestUnlock();
    Steps(STEP_ONE);
    ExpectRelocksAfterLateMoves();
}

static void LockCheck_two_requests_before_lock_moves(void)
{
    StartStuckLock();
    RequestUnlock();
    Steps(STEP_ONE);
    RequestUnlock();
    Steps(STEP_ONE);
    ExpectRelocksAfterLateMoves();
}

/* 解錠の指示が届かず、前の施錠だけが効いた。動く前の「解錠」を、動いた証拠にしない */
static void LockCheck_unlock_is_sent_again_when_old_lock_wins(void)
{
    StartStuckLock();
    RequestUnlock();
    Steps(STEP_ONE);
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(BEFORE_CHECK - STEP_ONE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES + 1U, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_INT(STATE_WAITING, Current);
}

/* 300 ms のあとは、いつもどおり。手で閉めたら「施錠」にする */
static void LockCheck_moved_by_hand_after_interrupted_lock(void)
{
    StartStuckLock();
    RequestUnlock();
    Steps(BEFORE_CHECK + STEP_ONE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
}

static void LockCheck_read_failure_is_unknown(void)
{
    Fake_SetLockResult(E_NOT_OK);
    Fake_SetLockState(LOCKSTATE_LOCKED);
    StartStuckLock();
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(TRIES, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(LockCheck_retries_at_300ms);
    RUN_TEST(LockCheck_stops_when_moved);
    RUN_TEST(LockCheck_lock_is_judged_again_during_wait);
    RUN_TEST(LockCheck_lock_is_judged_again_at_300ms);
    RUN_TEST(LockCheck_unlock_is_judged_again_during_wait);
    RUN_TEST(LockCheck_unlock_is_judged_again_at_300ms);
    RUN_TEST(LockCheck_unlock_retry_keeps_hold);
    RUN_TEST(LockCheck_moved_back_while_checking_lock);
    RUN_TEST(LockCheck_moved_back_while_checking_unlock);
    RUN_TEST(LockCheck_stops_after_three_locks);
    RUN_TEST(LockCheck_stops_after_three_unlocks);
    RUN_TEST(LockCheck_10s_starts_at_last_unlock);
    RUN_TEST(LockCheck_unknown_lock_is_sent_three_times);
    RUN_TEST(LockCheck_unknown_unlock_is_sent_three_times);
    RUN_TEST(LockCheck_fault_waits_200ms_at_start);
    RUN_TEST(LockCheck_fault_causes_are_cleared_separately);
    RUN_TEST(LockCheck_fault_is_not_cleared_without_moving);
    RUN_TEST(LockCheck_moved_by_hand_changes_only_state);
    RUN_TEST(LockCheck_moved_by_hand_through_unknown);
    RUN_TEST(LockCheck_moved_by_hand_before_first_lock);
    RUN_TEST(LockCheck_moved_by_hand_when_locking);
    RUN_TEST(LockCheck_request_while_checking_starts_again);
    RUN_TEST(LockCheck_request_while_checking_denied);
    RUN_TEST(LockCheck_request_before_lock_moves);
    RUN_TEST(LockCheck_two_requests_before_lock_moves);
    RUN_TEST(LockCheck_unlock_is_sent_again_when_old_lock_wins);
    RUN_TEST(LockCheck_moved_by_hand_after_interrupted_lock);
    RUN_TEST(LockCheck_read_failure_is_unknown);
    failed = UNITY_END();
    return failed;
}

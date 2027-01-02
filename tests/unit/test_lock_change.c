/* 前の指示で、錠があとから動くときと、確かめの終わりに錠の状態が一瞬だけ分からないときと、
 * 施錠できなかったあとの、10秒ごとの出し直し（SWR-053）の単体テスト。
 * ほかの場面は test_lock_check.c。
 * 同じテストを、20 ms の周期でも作る（unlock_period.h） */
#include "Rte.h"
#include "lock_check_reset.h"
#include "unity.h"
#include "unlock_period.h" /* SmartUnlock.c より先。後だと、回数が替わらない */
#include "unlock_rte.h"

/* 中の状態を見るため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define BEFORE_RELOCK ((10000U / TEST_STEP_PERIOD_MS) - 1U) /* 10秒の1周期前 */
#define STEP_ONE (1U)
#define LONG_WHILE (5000U)
#define TRIES (3U)        /* 設定から読まずに書く */
#define RELOCK_TRIES (2U) /* 上と同じ。10秒ごとの回数 */
#define AFTER_TWO_TRIES (2U)
#define AFTER_THREE_TRIES (3U)
#define AFTER_TEN_SECONDS (4U) /* 3回のあと、10秒後の1回目 */

static void StartStuckLock(void);
static void ExpectRelocksAfterLateMoves(void);
static void LockCheck_request_before_lock_moves(void);
static void LockCheck_request_before_first_lock_state(void);
static void LockCheck_two_requests_before_lock_moves(void);
static void LockCheck_unlock_is_sent_again_when_old_lock_wins(void);
static void LockCheck_moved_by_hand_after_interrupted_lock(void);
static void StartRelockOfLocked(void);
static void StartLostRelock(void);
static void LockCheck_one_unknown_lock_state_is_not_moved(void);
static void LockCheck_one_unknown_unlock_state_is_not_moved(void);
static void LockCheck_moved_by_hand_after_given_up_unlock(void);
static void LockCheck_moved_by_hand_just_after_relock(void);
static void LockCheck_second_relock_is_judged_again(void);
static void LockCheck_stops_after_three_locks(void);
static void StartRequestAfterHandLock(void);
static void LockCheck_request_just_after_locked_by_hand(void);
static void LockCheck_late_unlock_after_locked_by_hand(void);

void setUp(void)
{
    Current = STATE_WAITING; /* アンロックして、10秒の自動ロックの直前。次の周期に、ロックの1回目を出す */
    ElapsedTicks = BEFORE_RELOCK;
    Fault = FAULTSTATE_NONE;
    SpeedLost = FAULTSTATE_NONE;
    SpeedWaitedCount = 0U;
    LockCheck_Reset();
    Fake_Reset();
}

void tearDown(void)
{
}

/* 10秒の施錠の1回目を出した所。錠は「解錠」で止まっている */
static void StartStuckLock(void)
{
    Fake_StopLock();
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockWrites());
}

/* 前の施錠と、そのあとの解錠の指示のとおりに、錠が遅れて動く。手で動かしたとみなさず、10秒で施錠する */
static void ExpectRelocksAfterLateMoves(void)
{
    uint32_t writes;

    writes = Fake_LockWrites();
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(STEP_ONE);
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(LATE_MOVE_TO_BEFORE_RELOCK);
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

/* 起動の直後で、錠の状態がまだ分からない。施錠を指示し、解錠を頼んだあとに、動く前の「解錠」が届く */
static void LockCheck_request_before_first_lock_state(void)
{
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    StartStuckLock();
    RequestUnlock();
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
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
    Steps(ONE_STEP_TO_BEFORE_CHECK);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_THREE_TRIES, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_INT(STATE_WAITING, Current);
}

/* 300 ms のあとは、いつもどおり。手で閉めたら「施錠」にする */
static void LockCheck_moved_by_hand_after_interrupted_lock(void)
{
    StartStuckLock();
    RequestUnlock();
    Steps(CHECK_AT_PERIOD);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
}

/* 施錠を3回出しても「解錠」のまま。最後の周期だけ、錠の状態が読めない。動いたとみなさない */
static void LockCheck_one_unknown_lock_state_is_not_moved(void)
{
    StartStuckLock();
    Steps(BEFORE_THREE_CHECKS);
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    Steps(STEP_ONE);
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_INT(STATE_WAITING, Current);
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
    Steps(CHECK_TO_BEFORE_RELOCK);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TEN_SECONDS, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
}

/* 解錠も同じ。「施錠」のままなのを見ていたので、錠が動かないと知らせる */
static void LockCheck_one_unknown_unlock_state_is_not_moved(void)
{
    Steps(CHECK_AT_PERIOD);
    Fake_StopLock();
    RequestUnlock();
    Steps(BEFORE_THREE_CHECKS);
    Fake_SetLockState(LOCKSTATE_UNKNOWN);
    Steps(STEP_ONE);
    Fake_SetLockState(LOCKSTATE_LOCKED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(UNLOCKDENIED_LOCK_STUCK, Fake_Denied());
    TEST_ASSERT_EQUAL_UINT8(FAULTSTATE_ACTIVE, Fake_LockFault());
}

/* 解錠の指示が3回とも読まれず、10秒の施錠を指示した所。錠は、ずっと「施錠」 */
static void StartRelockOfLocked(void)
{
    Steps(CHECK_AT_PERIOD);
    Fake_StopLock();
    RequestUnlock();
    Steps(THREE_CHECKS);
    Steps(CHECK_TO_BEFORE_RELOCK);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
}

/* 上の施錠の指示も、錠に届かなかった所 */
static void StartLostRelock(void)
{
    StartRelockOfLocked();
    Steps(CHECK_AT_PERIOD);
}

/* 解錠をやめたあとでも、中の人が手で開けた錠は、施錠し直さない（SWR-054） */
static void LockCheck_moved_by_hand_after_given_up_unlock(void)
{
    uint32_t writes;

    StartLostRelock();
    writes = Fake_LockWrites();
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current);
    TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
}

/* 「施錠」の錠に施錠を指示したすぐあとに、中の人が手で開けた。300 ms の間でも、施錠し直さない（SWR-054） */
static void LockCheck_moved_by_hand_just_after_relock(void)
{
    uint32_t writes;

    StartRelockOfLocked();
    Steps(STEP_ONE);
    writes = Fake_LockWrites();
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current);
    TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
}

/* 10秒ごとの2回の間に、1周期だけドアが開いたら、2回目を出さない（SG-001） */
static void LockCheck_second_relock_is_judged_again(void)
{
    StartStuckLock();
    Steps(THREE_CHECKS);
    Steps(CHECK_TO_BEFORE_RELOCK);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TEN_SECONDS, Fake_LockWrites());
    Fake_SetDoor(DOORSTATE_OPEN);
    Steps(STEP_ONE);
    Fake_SetDoor(DOORSTATE_CLOSED);
    Steps(LONG_WHILE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TEN_SECONDS, Fake_LockWrites());
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current);
}

/* 3回のあとは、最後に出した周期から10秒ごとに、300 ms あけて2回だけ */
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
        writes = TRIES + (i * RELOCK_TRIES);
        TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
        Steps(STEP_ONE);
        writes = writes + 1U;
        TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
        Steps(BEFORE_CHECK);
        TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
        Steps(STEP_ONE);
        writes = writes + 1U;
        TEST_ASSERT_EQUAL_UINT32(writes, Fake_LockWrites());
        TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
        Steps(BEFORE_10S_AT_PERIOD);
    }
    TEST_ASSERT_EQUAL_UINT32(1U, Fake_LockFaultWrites());
}

/* 「解錠のまま」の錠を手で閉めた直後に、要求が通った所。錠の状態は、まだ閉める前の「解錠」が届いている */
static void StartRequestAfterHandLock(void)
{
    Steps(CHECK_AT_PERIOD);
    Fake_StopLock();
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_INT(STATE_HOLD, Current);
    RequestUnlock();
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Steps(STEP_ONE);
    Fake_SetLockState(LOCKSTATE_LOCKED); /* 手で閉めた結果が、あとから届いた */
}

/* 解錠の指示が届いていなければ、出し直す。古い「解錠」を、動いた証拠にしない */
static void LockCheck_request_just_after_locked_by_hand(void)
{
    StartRequestAfterHandLock();
    Steps(ONE_STEP_TO_BEFORE_CHECK);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT32(AFTER_THREE_TRIES, Fake_LockWrites());
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_UNLOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_INT(STATE_WAITING, Current);
}

/* 解錠の指示で、遅れて動いた。手で動かしたとみなさず、10秒で施錠する */
static void LockCheck_late_unlock_after_locked_by_hand(void)
{
    uint32_t rest;

    rest = TO_STEP_BEFORE_RELOCK - STEP_ONE;
    StartRequestAfterHandLock();
    Steps(STEP_ONE);
    Fake_SetLockState(LOCKSTATE_UNLOCKED);
    Steps(rest);
    TEST_ASSERT_EQUAL_INT(STATE_WAITING, Current);
    TEST_ASSERT_EQUAL_UINT32(AFTER_TWO_TRIES, Fake_LockWrites());
    Fake_RepairLock();
    Steps(STEP_ONE);
    Steps(STEP_ONE);
    TEST_ASSERT_EQUAL_UINT8(LOCKCOMMAND_LOCK, Fake_Lock());
    TEST_ASSERT_EQUAL_INT(STATE_LOCKED, Current);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(LockCheck_request_before_lock_moves);
    RUN_TEST(LockCheck_request_before_first_lock_state);
    RUN_TEST(LockCheck_two_requests_before_lock_moves);
    RUN_TEST(LockCheck_unlock_is_sent_again_when_old_lock_wins);
    RUN_TEST(LockCheck_moved_by_hand_after_interrupted_lock);
    RUN_TEST(LockCheck_one_unknown_lock_state_is_not_moved);
    RUN_TEST(LockCheck_one_unknown_unlock_state_is_not_moved);
    RUN_TEST(LockCheck_moved_by_hand_after_given_up_unlock);
    RUN_TEST(LockCheck_moved_by_hand_just_after_relock);
    RUN_TEST(LockCheck_second_relock_is_judged_again);
    RUN_TEST(LockCheck_stops_after_three_locks);
    RUN_TEST(LockCheck_request_just_after_locked_by_hand);
    RUN_TEST(LockCheck_late_unlock_after_locked_by_hand);
    failed = UNITY_END();
    return failed;
}

/* 錠が前の指示で動く前に、逆の指示に替えたとき（SWR-053）の単体テスト。ほかの場面は test_lock_check.c。
 * 同じテストを、20 ms の周期でも作る（unlock_period.h） */
#include "Rte.h"
#include "lock_check_reset.h"
#include "unity.h"
#include "unlock_period.h" /* SmartUnlock.c より先。後だと、回数が替わらない */
#include "unlock_rte.h"

/* 中の状態を見るため、SWC のソースを直に取り込む */
#include "SmartUnlock.c" /* NOLINT */

#define STEP_ONE (1U)
#define AFTER_TWO_TRIES (2U)
#define AFTER_THREE_TRIES (3U)

static void StartStuckLock(void);
static void ExpectRelocksAfterLateMoves(void);
static void LockCheck_request_before_lock_moves(void);
static void LockCheck_two_requests_before_lock_moves(void);
static void LockCheck_unlock_is_sent_again_when_old_lock_wins(void);
static void LockCheck_moved_by_hand_after_interrupted_lock(void);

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

/* 起動の施錠の1回目を出した所。錠は「解錠」で止まっている */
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

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(LockCheck_request_before_lock_moves);
    RUN_TEST(LockCheck_two_requests_before_lock_moves);
    RUN_TEST(LockCheck_unlock_is_sent_again_when_old_lock_wins);
    RUN_TEST(LockCheck_moved_by_hand_after_interrupted_lock);
    failed = UNITY_END();
    return failed;
}

/* 認証に通ったフレームを、保存できてから、届いた順に渡す（SWR-013・SWR-021・SWR-024） */
#include "Std_Types.h"
#include "held_bench.h"
#include "unity.h"

#define IN_TAG_AT (20U) /* フレームの中の、認証タグのバイト（タグは、カウンター 8 と暗号文 8 のあと） */
/* 期限（LIMIT）の少し手前 */
#define LIMIT_LESS_1 (19U)
#define LIMIT_LESS_2 (18U)
#define LIMIT_LESS_6 (14U)

_Static_assert(LIMIT_LESS_1 == (LIMIT - 1U), "LIMIT_LESS_1 の値");
_Static_assert(LIMIT_LESS_2 == (LIMIT - 2U), "LIMIT_LESS_2 の値");
_Static_assert(LIMIT_LESS_6 == (LIMIT - 6U), "LIMIT_LESS_6 の値");

static void SWR024_delivers_once_after_saved(void);
static void SWR013_failed_save_is_not_delivered(void);
static void SWR013_restart_before_and_after_saved(void);
static void SWR024_frames_while_saving(void);
static void SWR024_busy_is_reported_once_per_save(void);
static void SWR024_late_save_is_not_delivered(void);
static void SWR024_late_speed_becomes_unknown_before_next_command(void);
static void SWR024_keeps_arrival_order(void);
static void SWR024_failed_save_lets_next_one_pass(void);
static void SWR024_newer_frame_dropped_before_failed_save(void);
static void SWR021_challenge_is_used_when_command_arrives(void);
static void SWR021_next_challenge_waits_for_command(void);

void setUp(void)
{
    Bench_Start();
}

void tearDown(void)
{
}

static void SWR024_delivers_once_after_saved(void)
{
    ReceiveCommand();
    NextTick();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Bench_Delivered());
    Complete(B_CMD, TRUE);
    TEST_ASSERT_EQUAL_STRING("", Bench_Delivered());
    NextTick();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());
    AssertStillUnlocks();
}

static void SWR013_failed_save_is_not_delivered(void)
{
    TestFrame speed;

    speed = Craft(SPEED, One);
    Receive(speed);
    Complete(SPEED, FALSE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:SPEED ", Bench_Events());
    Receive(speed); /* カウンターは進んでいない */
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    AssertStillUnlocks();
}

/* 保存中に電源が切れると、そのフレームは渡されていない。渡されたフレームは、起動し直しても通らない */
static void SWR013_restart_before_and_after_saved(void)
{
    TestFrame speed;

    speed = Craft(SPEED, One);
    Receive(speed);
    Start();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Bench_Delivered());
    Bench_LoseSave(SPEED); /* 途中の保存は、電源と一緒に消えた */
    Receive(speed);
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    Start();
    Receive(speed);
    TEST_ASSERT_EQUAL_STRING("FRESHNESS_FAILED:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

static void SWR024_frames_while_saving(void)
{
    uint32_t i;
    TestFrame older;
    TestFrame held;
    TestFrame broken;

    older = Craft(SPEED, One);
    held = Craft(SPEED, One);
    broken = Craft(SPEED, One);
    broken.data[IN_TAG_AT] ^= 1U;
    Receive(held);
    Receive(held);
    Receive(older);
    Receive(broken);
    TEST_ASSERT_EQUAL_STRING("FRESHNESS_FAILED:SPEED FRESHNESS_FAILED:SPEED AUTH_FAILED:SPEED ",
                             Bench_Events());
    Bench_ClearEvents();
    for (i = 0U; i < 3U; i++)
    {
        ReceiveNew(SPEED, One);
    }
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED ", Bench_Events()); /* 1回の保存につき、1回だけ記録する */
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Requests(SPEED));
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S?", Bench_Delivered());   /* 新しい値を捨てたので、古い値を信じさせない */
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_Requests(SPEED)); /* 捨てた番号も覚える */
    TEST_ASSERT_EQUAL_UINT64(Bench_LastCounter(), Bench_Requested(SPEED));
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S?", Bench_Delivered()); /* 中身は渡さない */
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

/* 保存が終わって次の保存を始めたら、捨てたことを、また1回記録する */
static void SWR024_busy_is_reported_once_per_save(void)
{
    ReceiveNew(SPEED, One);
    ReceiveNew(SPEED, One);
    Complete(SPEED, TRUE);
    NextTick();
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED ", Bench_Events());
    Bench_ClearEvents();
    ReceiveNew(SPEED, One);
    ReceiveNew(SPEED, One);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED ", Bench_Events()); /* 次の保存では、また記録する */
    Complete(SPEED, TRUE);
    NextTick();
    Complete(SPEED, TRUE);
    NextTick();
    AssertStillUnlocks();
}

static void SWR024_late_save_is_not_delivered(void)
{
    TestFrame speed;
    TestFrame next;

    speed = Craft(SPEED, One);
    next = Craft(SPEED, One);
    Receive(speed);
    Bench_MoveClock(LIMIT_LESS_2);
    Complete(SPEED, TRUE);
    NextTick(); /* 190 ms */
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    Receive(next);
    Bench_MoveClock(LIMIT_LESS_1);
    Complete(SPEED, TRUE);
    NextTick(); /* 200 ms */
    TEST_ASSERT_EQUAL_STRING("S?", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events());
    Receive(next); /* カウンターは進んでいる */
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED FRESHNESS_FAILED:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

/* 走り出した車速が間に合わなかったら、そのあとの要求より先に、前の車速を「分からない」にする */
static void SWR024_late_speed_becomes_unknown_before_next_command(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One);
    Bench_MoveClock(5U);
    ReceiveAnswer(challenge);
    Complete(B_CMD, TRUE);
    Bench_MoveClock(LIMIT_LESS_6);
    Complete(SPEED, TRUE);
    NextTick(); /* 車速は 200 ms、要求は 150 ms */
    TEST_ASSERT_EQUAL_STRING("?C", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events());
}

/* 先に届いた車速（走行中かもしれない）より先に、解錠の要求を渡さない */
static void SWR024_keeps_arrival_order(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One);
    ReceiveAnswer(challenge);
    Complete(B_CMD, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Bench_Delivered());
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("SC", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());
}

static void SWR024_failed_save_lets_next_one_pass(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One);
    ReceiveAnswer(challenge);
    Complete(B_CMD, TRUE);
    Complete(SPEED, FALSE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:SPEED ", Bench_Events());
}

/* 保存に失敗しても、待つ間に新しい車速を捨てたことは変わらない。前の「停車中」を信じさせない */
static void SWR024_newer_frame_dropped_before_failed_save(void)
{
    ReceiveNew(SPEED, One);
    ReceiveNew(SPEED, One);
    Complete(SPEED, FALSE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("?", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED NVM_WRITE_FAILED:SPEED ", Bench_Events());
    Complete(SPEED, TRUE);
    NextTick();
    AssertStillUnlocks();
}

static void SWR021_challenge_is_used_when_command_arrives(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveAnswer(challenge);
    ReceiveAnswer(challenge);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_MISSING:CMD ", Bench_Events());
    Complete(B_CMD, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Bench_Delivered());
    AssertStillUnlocks();
}

/* 要求の保存が終わるまで、次の開始の合図も渡さない。新しい問いを出すのは、前の要求を渡したあと */
static void SWR021_next_challenge_waits_for_command(void)
{
    uint32_t before;

    ReceiveCommand();
    before = Bench_SentCount(B_CHALLENGE);
    ReceiveNew(B_START, Zero);
    Complete(B_START, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(before, Bench_SentCount(B_CHALLENGE));
    Complete(B_CMD, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Bench_SentCount(B_CHALLENGE));
    TEST_ASSERT_EQUAL_STRING("C", Bench_Delivered());
    AssertStillUnlocks();
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR024_delivers_once_after_saved);
    RUN_TEST(SWR013_failed_save_is_not_delivered);
    RUN_TEST(SWR013_restart_before_and_after_saved);
    RUN_TEST(SWR024_frames_while_saving);
    RUN_TEST(SWR024_busy_is_reported_once_per_save);
    RUN_TEST(SWR024_late_save_is_not_delivered);
    RUN_TEST(SWR024_late_speed_becomes_unknown_before_next_command);
    RUN_TEST(SWR024_keeps_arrival_order);
    RUN_TEST(SWR024_failed_save_lets_next_one_pass);
    RUN_TEST(SWR024_newer_frame_dropped_before_failed_save);
    RUN_TEST(SWR021_challenge_is_used_when_command_arrives);
    RUN_TEST(SWR021_next_challenge_waits_for_command);
    failed = UNITY_END();
    return failed;
}

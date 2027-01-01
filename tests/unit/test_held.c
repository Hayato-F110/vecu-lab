/* 認証に通ったフレームを、保存できてから、届いた順に渡す（SWR-013・SWR-021・SWR-024） */
#include <string.h>

#include "Os.h"
#include "Std_Types.h"
#include "exchange.h"
#include "held_bench.h"
#include "unity.h"

#define IN_TAG_AT (20U) /* フレームの中の、認証タグのバイト（タグは、カウンター 8 と暗号文 8 のあと） */
/* 期限（LIMIT）の少し手前 */
#define LIMIT_LESS_1 (19U)
#define LIMIT_LESS_2 (18U)
#define LIMIT_LESS_6 (14U)
/* 期限の周期から、時計が一周する1つ前の周期まで */
#define REST_OF_LAP (4294967275U)
#define NEAR_WRAP (4294967290U) /* 時計が 0 に戻る6周期前 */
#define HALF_LIMIT (5U)
#define MANY_NEW (3U) /* 続けて届く、新しいフレームの数 */

static void constants_agree(void);
static void SWR024_delivers_once_after_saved(void);
static void SWR013_failed_save_is_not_delivered(void);
static void SWR013_restart_before_and_after_saved(void);
static void SWR024_frames_while_saving(void);
static void SWR024_busy_is_reported_once_per_save(void);
static void SWR024_late_save_is_not_delivered(void);
static void SWR024_late_frame_is_dropped_while_saving(void);
static void SWR024_late_frame_behind_first_is_dropped(void);
static void SWR024_limit_is_same_across_clock_wrap(void);
static void SWR024_expired_frame_never_revives(void);
static void SWR024_late_frame_is_refused_even_if_not_saved(void);
static void SWR024_newer_frame_after_late_is_remembered(void);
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
    for (i = 0U; i < MANY_NEW; i++)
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

/* 保存が終わらなくても、期限の周期に捨てて、前の車速を信じさせない */
static void SWR024_late_frame_is_dropped_while_saving(void)
{
    ReceiveNew(SPEED, One);
    Bench_MoveClock(LIMIT_LESS_2);
    NextTick(); /* 190 ms */
    TEST_ASSERT_EQUAL_STRING("", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());
    NextTick(); /* 200 ms */
    TEST_ASSERT_EQUAL_STRING("?", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events());
    NextTick();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("?", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events()); /* 1回だけ記録する */
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("?", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

/* 列の後ろのフレームも、先頭の保存を待たずに、期限の周期に捨てる */
static void SWR024_late_frame_behind_first_is_dropped(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One);
    NextTick();
    ReceiveAnswer(challenge);
    Complete(B_CMD, TRUE);
    Bench_MoveClock(LIMIT_LESS_2);
    NextTick(); /* 車速は 200 ms、要求は 190 ms */
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events());
    NextTick();
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED NVM_LATE:CMD ", Bench_Events());
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("??", Bench_Delivered());
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

/* 待つ間に時計が 0 に戻っても、190 ms は渡し、200 ms は捨てる */
static void SWR024_limit_is_same_across_clock_wrap(void)
{
    uint32_t now;
    uint32_t rest;

    now = Os_GetTick();
    rest = NEAR_WRAP - now;
    Bench_MoveClock(rest);
    ReceiveNew(SPEED, One);
    Bench_MoveClock(LIMIT_LESS_2);
    Complete(SPEED, TRUE);
    NextTick(); /* 190 ms */
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    now = Os_GetTick();
    rest = NEAR_WRAP - now; /* もう一度、一周の手前まで進める */
    Bench_MoveClock(rest);
    ReceiveNew(SPEED, One);
    Bench_MoveClock(LIMIT_LESS_1);
    Complete(SPEED, TRUE);
    NextTick(); /* 200 ms */
    TEST_ASSERT_EQUAL_STRING("S?", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

/* 保存を待つ間に時計が一周して、届いた時刻と同じ値に戻っても、古いフレームを渡さない */
static void SWR024_expired_frame_never_revives(void)
{
    ReceiveCommand();
    ReceiveNew(SPEED, One);
    Bench_MoveClock(LIMIT_LESS_1);
    NextTick(); /* 200 ms。本物の時計は、期限の周期を飛ばさない */
    Bench_MoveClock(REST_OF_LAP);
    Complete(B_CMD, TRUE);
    Complete(SPEED, TRUE);
    NextTick(); /* 届いてから、ちょうど一周 */
    TEST_ASSERT_EQUAL_STRING("??", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:CMD NVM_LATE:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

/* 遅れて捨てた番号の保存に失敗しても、動いている間は、同じフレームを断る */
static void SWR024_late_frame_is_refused_even_if_not_saved(void)
{
    TestFrame speed;

    speed = Craft(SPEED, One);
    Receive(speed);
    Bench_MoveClock(LIMIT_LESS_1);
    NextTick();
    Complete(SPEED, FALSE);
    NextTick();
    Receive(speed);
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED NVM_WRITE_FAILED:SPEED FRESHNESS_FAILED:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

/* 遅れて捨てたあと、番号の保存が終わる前に届いたフレームも捨て、その番号も覚える */
static void SWR024_newer_frame_after_late_is_remembered(void)
{
    TestFrame newer;

    ReceiveNew(SPEED, One);
    Bench_MoveClock(LIMIT_LESS_1);
    NextTick();
    newer = Craft(SPEED, One);
    Receive(newer);
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED NVM_BUSY:SPEED ", Bench_Events());
    Complete(SPEED, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT64(Bench_LastCounter(), Bench_Requested(SPEED));
    Bench_MoveClock(LIMIT);
    NextTick(); /* 番号だけの保存が長くかかっても、記録は増えない */
    Complete(SPEED, TRUE);
    NextTick();
    Receive(newer);
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED NVM_BUSY:SPEED FRESHNESS_FAILED:SPEED ", Bench_Events());
    AssertStillUnlocks();
}

/* 走り出した車速が間に合わなかったら、そのあとの要求より先に、前の車速を「分からない」にする */
static void SWR024_late_speed_becomes_unknown_before_next_command(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One);
    Bench_MoveClock(HALF_LIMIT);
    ReceiveAnswer(challenge);
    Complete(B_CMD, TRUE);
    Bench_MoveClock(LIMIT_LESS_6);
    Complete(SPEED, TRUE);
    NextTick(); /* 車速は 200 ms、要求は 150 ms */
    TEST_ASSERT_EQUAL_STRING("?C", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Bench_Events());
    explicit_bzero(challenge, LENGTH);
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
    explicit_bzero(challenge, LENGTH);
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
    explicit_bzero(challenge, LENGTH);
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
    explicit_bzero(challenge, LENGTH);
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

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(LIMIT - 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, LIMIT_LESS_1);
    expected = (uint64_t)(LIMIT - 2U);
    TEST_ASSERT_EQUAL_UINT64(expected, LIMIT_LESS_2);
    expected = (uint64_t)(LIMIT - 6U);
    TEST_ASSERT_EQUAL_UINT64(expected, LIMIT_LESS_6);
    expected = (uint64_t)(UINT32_MAX - LIMIT);
    TEST_ASSERT_EQUAL_UINT64(expected, REST_OF_LAP);
    expected = (uint64_t)(UINT32_MAX - 5U);
    TEST_ASSERT_EQUAL_UINT64(expected, NEAR_WRAP);
    expected = (uint64_t)(EXCHANGE_KEY);
    TEST_ASSERT_EQUAL_UINT64(expected, UNLOCK_KEY);
    expected = (uint64_t)(EXCHANGE_LENGTH);
    TEST_ASSERT_EQUAL_UINT64(expected, LENGTH);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR024_delivers_once_after_saved);
    RUN_TEST(SWR013_failed_save_is_not_delivered);
    RUN_TEST(SWR013_restart_before_and_after_saved);
    RUN_TEST(SWR024_frames_while_saving);
    RUN_TEST(SWR024_busy_is_reported_once_per_save);
    RUN_TEST(SWR024_late_save_is_not_delivered);
    RUN_TEST(SWR024_late_frame_is_dropped_while_saving);
    RUN_TEST(SWR024_late_frame_behind_first_is_dropped);
    RUN_TEST(SWR024_limit_is_same_across_clock_wrap);
    RUN_TEST(SWR024_expired_frame_never_revives);
    RUN_TEST(SWR024_late_frame_is_refused_even_if_not_saved);
    RUN_TEST(SWR024_newer_frame_after_late_is_remembered);
    RUN_TEST(SWR024_late_speed_becomes_unknown_before_next_command);
    RUN_TEST(SWR024_keeps_arrival_order);
    RUN_TEST(SWR024_failed_save_lets_next_one_pass);
    RUN_TEST(SWR024_newer_frame_dropped_before_failed_save);
    RUN_TEST(SWR021_challenge_is_used_when_command_arrives);
    RUN_TEST(SWR021_next_challenge_waits_for_command);
    failed = UNITY_END();
    return failed;
}

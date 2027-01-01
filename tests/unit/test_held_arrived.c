/* 「相手は動いている」という知らせ（SWR-051）。届かない故障で、疑う相手を取り違えないため */
#include <string.h>

#include "Std_Types.h"
#include "held_bench.h"
#include "unity.h"

#define IN_TAG_AT (20U) /* フレームの中の、認証タグのバイト */
#define ONE_BIT (1U)
#define LIMIT_LESS_1 (19U) /* 保存を待つ期限の、1周期前 */
#define IN_TIME (16U)      /* これまでに保存が終われば、問いは相手の期限に間に合う */
#define TOO_LATE (17U)     /* 上の、1周期あと */

static void Ticks(uint32_t count);
static void SWR051_authentic_frame_is_arrival(void);
static void SWR051_plain_message_is_arrival(void);
static void SWR051_rejected_frame_is_not_arrival(void);
static void SWR051_answered_start_is_not_arrival(void);
static void SWR051_own_failure_to_save_start(void);
static void SWR051_own_delay_to_save_start(void);
static void SWR051_replayed_start_is_not_arrival(void);
static void SWR051_replayed_start_without_answer(void);
static void SWR051_replayed_plain_is_not_arrival(void);
static void SWR051_answer_just_before_limit(void);
static uint32_t ArrivalsAfterSave(uint32_t duration);

void setUp(void)
{
    Bench_Start();
}

void tearDown(void)
{
}

static void Ticks(uint32_t count)
{
    uint32_t i;

    for (i = 0U; i < count; i++)
    {
        NextTick();
    }
}

/* 認証に通った時に知らせる。保存の結果は待たない */
static void SWR051_authentic_frame_is_arrival(void)
{
    ReceiveCommand();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
    Complete(B_CMD, FALSE);
    Ticks(LIMIT);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
}

static void SWR051_plain_message_is_arrival(void)
{
    ReceiveNew(SPEED, One);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(SPEED));
    ReceiveNew(SPEED, One); /* 前の保存が終わっていないので、捨てる。それでも、届いている */
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_Arrivals(SPEED));
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals(B_CMD));
}

/* 偽・再送・問いなしのフレームでは、故障を消せない。最後に、正規のフレームで知らせる */
static void SWR051_rejected_frame_is_not_arrival(void)
{
    static uint8_t challenge[LENGTH];
    TestFrame old;
    TestFrame fake;

    old = Craft(SPEED, One);
    fake = Craft(SPEED, One);
    fake.data[IN_TAG_AT] ^= ONE_BIT;
    Receive(fake);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals(SPEED));
    ReceiveNew(SPEED, One);
    Complete(SPEED, TRUE); /* 後ろに並ぶ開始の合図を、渡せるようにする */
    NextTick();
    Receive(old);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(SPEED));
    ReceiveAnswer(Zero); /* 問いを出していない */
    IssueChallenge(challenge);
    ReceiveAnswer(Zero); /* 別の問いへの答え */
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals(B_CMD));
    ReceiveAnswer(challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
    explicit_bzero(challenge, LENGTH);
}

/* 問いを返せたのに答えが来ないのは、届かないということ。開始の合図だけで、故障を消さない */
static void SWR051_answered_start_is_not_arrival(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    Ticks(LIMIT);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals(B_CMD));
    explicit_bzero(challenge, LENGTH);
}

static void SWR051_own_failure_to_save_start(void)
{
    ReceiveNew(B_START, Zero);
    Complete(B_START, FALSE);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals(B_CMD));
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals(B_START)); /* 知らせるのは、SWC が受けるメッセージの番号 */
}

/* 保存が終わらない間も、合図が届くたびに知らせる。終わった時には、もう知らせない（合図はずっと前に届いた） */
static void SWR051_own_delay_to_save_start(void)
{
    ReceiveNew(B_START, Zero);
    Ticks(LIMIT_LESS_1);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals(B_CMD));
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
    ReceiveNew(B_START, Zero);
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_Arrivals(B_CMD));
    ReceiveNew(B_START, Zero);
    TEST_ASSERT_EQUAL_UINT32(3U, Bench_Arrivals(B_CMD));
    Ticks(LIMIT);
    Complete(B_START, FALSE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(3U, Bench_Arrivals(B_CMD));
}

/* 保存できない間は、番号が進まず、同じ合図がまた認証に通る。録った合図の再送で、故障を消させない */
static void SWR051_replayed_start_is_not_arrival(void)
{
    TestFrame old;

    old = Craft(B_START, Zero);
    Receive(old);
    Complete(B_START, FALSE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
    Receive(old);
    Receive(old); /* 保存を待つ間の再送 */
    Complete(B_START, FALSE);
    NextTick();
    Receive(old);
    Ticks(LIMIT); /* 保存が遅れたときの再送 */
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
    Complete(B_START, FALSE);
    NextTick();
    ReceiveNew(B_START, Zero); /* 正規の、新しい合図 */
    Complete(B_START, FALSE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_Arrivals(B_CMD));
}

/* 保存が戻ったあと、問いを送れない間の再送。合図1つごとに故障を隠させない */
static void SWR051_replayed_start_without_answer(void)
{
    TestFrame old;

    old = Craft(B_START, Zero);
    Receive(old);
    Complete(B_START, FALSE);
    NextTick();
    Bench_SetSendFails(TRUE);
    Receive(old);
    Complete(B_START, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(B_CMD));
    ReceiveNew(B_START, Zero); /* 正規の、新しい合図 */
    Complete(B_START, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_Arrivals(B_CMD));
}

static void SWR051_replayed_plain_is_not_arrival(void)
{
    TestFrame old;

    old = Craft(SPEED, One);
    Receive(old);
    Complete(SPEED, FALSE);
    NextTick();
    Receive(old);
    Complete(SPEED, FALSE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals(SPEED));
    ReceiveNew(SPEED, One);
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_Arrivals(SPEED));
}

/* 開始の合図の保存が、duration 周期目に終わったときに、知らせた回数。問いは、どちらも返せている */
static uint32_t ArrivalsAfterSave(uint32_t duration)
{
    uint32_t arrivals;
    uint32_t unfinished;

    Bench_Start(); /* 前に数えた分を、0 に戻す */
    unfinished = duration - 1U;
    ReceiveNew(B_START, Zero);
    Ticks(unfinished);
    Complete(B_START, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(B_CHALLENGE));
    arrivals = Bench_Arrivals(B_CMD);
    return arrivals;
}

/* 期限の間際に返した問いは、相手の期限に間に合わない。答えが来ないのは、この ECU の都合 */
static void SWR051_answer_just_before_limit(void)
{
    uint32_t arrivals;

    arrivals = ArrivalsAfterSave(IN_TIME);
    TEST_ASSERT_EQUAL_UINT32(0U, arrivals);
    arrivals = ArrivalsAfterSave(TOO_LATE);
    TEST_ASSERT_EQUAL_UINT32(1U, arrivals);
    arrivals = ArrivalsAfterSave(LIMIT_LESS_1);
    TEST_ASSERT_EQUAL_UINT32(1U, arrivals);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR051_authentic_frame_is_arrival);
    RUN_TEST(SWR051_plain_message_is_arrival);
    RUN_TEST(SWR051_rejected_frame_is_not_arrival);
    RUN_TEST(SWR051_answered_start_is_not_arrival);
    RUN_TEST(SWR051_own_failure_to_save_start);
    RUN_TEST(SWR051_own_delay_to_save_start);
    RUN_TEST(SWR051_replayed_start_is_not_arrival);
    RUN_TEST(SWR051_replayed_start_without_answer);
    RUN_TEST(SWR051_replayed_plain_is_not_arrival);
    RUN_TEST(SWR051_answer_just_before_limit);
    failed = UNITY_END();
    return failed;
}

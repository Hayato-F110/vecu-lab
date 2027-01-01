/* 保存を待つ間の、送り手（SWR-014・SWR-022・SWR-023） */
#include "Challenge.h"
#include "SecPdu.h"
#include "Std_Types.h"
#include "held_bench.h"
#include "unity.h"

#define RESERVE (1024U) /* まとめて予約する数（SWR-014）。設定から読まずに書く */
#define HALF_RESERVE (512U)
#define LAST_OF_RESERVE (1023U)
#define COUNTER_LOW_AT (7U)  /* フレームの中の、カウンターのいちばん下のバイト */
#define COUNTER_NEXT_AT (6U) /* その1つ上のバイト */
#define LIMIT_LESS_1 (19U)
#define HALF_LIMIT (5U)

static void constants_agree(void);
static void SWR022_judges_time_at_arrival(void);
static void SWR022_challenge_before_press_is_not_answered(void);
static void SWR023_lost_challenge_times_out(void);
static void SWR023_late_challenge_times_out(void);
static void SWR014_reserves_at_start(void);
static void SWR014_does_not_start_without_reservation(void);
static void SWR014_next_reservation_is_made_in_advance(void);
static void SWR014_stops_at_end_of_reservation(void);

void setUp(void)
{
    Bench_Start();
}

void tearDown(void)
{
}

/* 時間内に届いた問いには、保存の分で 200 ms を過ぎても答える。時間切れとも記録しない */
static void SWR022_judges_time_at_arrival(void)
{
    Press();
    Bench_MoveClock(LIMIT_LESS_1);
    ReceiveNew(A_CHALLENGE, One);
    Bench_MoveClock(HALF_LIMIT);
    Challenge_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(A_CMD));
    Complete(A_CHALLENGE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(A_CMD));
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());

    Press();
    Bench_MoveClock(LIMIT);
    ReceiveNew(A_CHALLENGE, One);
    Complete(A_CHALLENGE, TRUE);
    NextTick();
    Challenge_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(A_CMD));
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED:A_CHALLENGE CHALLENGE_TIMEOUT:A_CMD ", Bench_Events());
}

/* 操作の前に届いた問いには、保存が操作のあとに終わっても答えない。その操作は、待ち続ける */
static void SWR022_challenge_before_press_is_not_answered(void)
{
    ReceiveNew(A_CHALLENGE, One);
    Press();
    Complete(A_CHALLENGE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(A_CMD));
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED:A_CHALLENGE ", Bench_Events());
    ReceiveNew(A_CHALLENGE, One);
    Press(); /* 2回目の操作。前の操作への問いにも答えない */
    Complete(A_CHALLENGE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(A_CMD));
    ReceiveNew(A_CHALLENGE, One);
    Complete(A_CHALLENGE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(A_CMD));
}

static void SWR023_lost_challenge_times_out(void)
{
    Press();
    ReceiveNew(A_CHALLENGE, One);
    Complete(A_CHALLENGE, FALSE);
    NextTick();
    Bench_MoveClock(LIMIT);
    Challenge_MainFunction();
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:A_CHALLENGE CHALLENGE_TIMEOUT:A_CMD ", Bench_Events());
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(A_CMD));
}

/* 時間内に届いた問いでも、保存が 200 ms を超えたら答えず、その周期に操作を終える */
static void SWR023_late_challenge_times_out(void)
{
    Press();
    ReceiveNew(A_CHALLENGE, One);
    Bench_MoveClock(LIMIT_LESS_1);
    NextTick();
    Challenge_MainFunction();
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:A_CHALLENGE CHALLENGE_TIMEOUT:A_CMD ", Bench_Events());
    Complete(A_CHALLENGE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(A_CMD));
    Press();
    ReceiveNew(A_CHALLENGE, One);
    Complete(A_CHALLENGE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(A_CMD)); /* 次の操作は通る */
}

static void SWR014_reserves_at_start(void)
{
    TEST_ASSERT_EQUAL_UINT64(RESERVE, Bench_Stored(A_START));
    TEST_ASSERT_TRUE(Bench_Exists(SPEED)); /* 受け手のファイルも、起動のときに作る */
    Press();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(A_START));
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Requests(A_START)); /* 送るときは、保存を待たない */
}

static void SWR014_does_not_start_without_reservation(void)
{
    Bench_SetWriteFails(TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Init());
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, One));
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(A_START));
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:CHALLENGE ", Bench_Events());
}

static void SWR014_next_reservation_is_made_in_advance(void)
{
    uint32_t i;
    uint8_t busy;

    for (i = 0U; i < HALF_RESERVE; i++)
    {
        Press();
    }
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Requests(A_START));
    Press();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Requests(A_START));
    TEST_ASSERT_TRUE(Bench_IsBoth(A_START));
    TEST_ASSERT_EQUAL_UINT64(HALF_RESERVE + RESERVE, Bench_Requested(A_START));
    Complete(A_START, TRUE);
    for (i = 0U; i < LAST_OF_RESERVE; i++)
    {
        Press();
        busy = Bench_IsBusy(A_START);
        if (busy == TRUE)
        {
            Complete(A_START, TRUE);
        }
        else
        {
            /* 予約は、まだ足りている */
        }
    }
    TEST_ASSERT_EQUAL_UINT32(HALF_RESERVE + RESERVE, Bench_SentCount(A_START));
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());
}

/* 次の予約の保存が終わらなければ、今の予約の終わりで止まる。起動し直しても、同じ値は使わない */
static void SWR014_stops_at_end_of_reservation(void)
{
    uint32_t i;

    for (i = 0U; i < RESERVE; i++)
    {
        Press();
    }
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, One));
    TEST_ASSERT_EQUAL_UINT32(RESERVE, Bench_SentCount(A_START));
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:A_START ", Bench_Events());
    Complete(A_START, FALSE);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, One)); /* もう一度頼む */
    Complete(A_START, TRUE);
    Press();
    TEST_ASSERT_EQUAL_HEX8(0x04U, Bench_SentByte(A_START, COUNTER_NEXT_AT)); /* 1025 = 0x0401 */
    TEST_ASSERT_EQUAL_HEX8(0x01U, Bench_SentByte(A_START, COUNTER_LOW_AT));
    Start();
    Press();
    TEST_ASSERT_EQUAL_HEX8(0x08U, Bench_SentByte(A_START, COUNTER_NEXT_AT)); /* 2049 = 0x0801 */
    TEST_ASSERT_EQUAL_HEX8(0x01U, Bench_SentByte(A_START, COUNTER_LOW_AT));
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(RESERVE - 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, LAST_OF_RESERVE);
    expected = (uint64_t)(LIMIT - 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, LIMIT_LESS_1);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR022_judges_time_at_arrival);
    RUN_TEST(SWR022_challenge_before_press_is_not_answered);
    RUN_TEST(SWR023_lost_challenge_times_out);
    RUN_TEST(SWR023_late_challenge_times_out);
    RUN_TEST(SWR014_reserves_at_start);
    RUN_TEST(SWR014_does_not_start_without_reservation);
    RUN_TEST(SWR014_next_reservation_is_made_in_advance);
    RUN_TEST(SWR014_stops_at_end_of_reservation);
    failed = UNITY_END();
    return failed;
}

/* 問い（チャレンジ）を待つ送り手（ecu_a）の単体テスト。SWR-022・SWR-023。受け手は test_challenge.c */
#include <stddef.h>

#include "SecPdu.h"
#include "Std_Types.h"
#include "challenge_bench.h"
#include "unity.h"

#define LONG_AFTER (60U)
#define BEFORE_TIMEOUT (15U)
#define ONE_TICK (1U)

static void constants_agree(void);
static void SWR022_answers_only_within_timeout(void);
static void SWR049_jump_before_timeout_is_answered(void);
static void SWR022_answers_once(void);
static void SWR022_does_not_answer_without_press(void);
static void SWR022_command_without_challenge_is_not_sent(void);
static void SWR023_gives_up_once_at_timeout(void);
static void SWR023_second_press_restarts(void);
static void SWR023_failed_start_does_not_wait(void);

void setUp(void)
{
    Bench_Start();
}

void tearDown(void)
{
}

static void SWR022_answers_only_within_timeout(void)
{
    Press();
    Bench_MoveClock(TIMEOUT); /* 時間切れの処理より先に、問いが届いた場合 */
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(CMD));
    Press();
    Advance(TIMEOUT_LAST);
    Answer();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(CMD));
}

/* ECU が止まって番号が一度に進んでも、期限の前なら答える */
static void SWR049_jump_before_timeout_is_answered(void)
{
    Press();
    Bench_MoveClock(TIMEOUT_LAST);
    Answer();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(CMD));
}

static void SWR022_answers_once(void)
{
    Press();
    Answer();
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(CMD));
    Advance(TIMEOUT); /* 答えたあとは、時間切れを記録しない */
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Events());
}

static void SWR022_does_not_answer_without_press(void)
{
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(CMD));
}

/* 呼ぶ側が問いを渡し忘れても、問いなしの要求は CAN に出さない。カウンターも使わない */
static void SWR022_command_without_challenge_is_not_sent(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Send(A_CMD, Bench_Unlock, NULL));
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(CMD));
    Press();
    Answer();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(CMD)); /* 問いがあれば送る */
}

static void SWR023_gives_up_once_at_timeout(void)
{
    Press();
    Advance(TIMEOUT_LAST);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Events());
    Advance(ONE_TICK);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_TIMEOUT", Bench_LastEvent());
    Advance(LONG_AFTER);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Events());
}

static void SWR023_second_press_restarts(void)
{
    Press();
    Advance(BEFORE_TIMEOUT);
    Press();
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_SentCount(START));
    Advance(TIMEOUT_LAST);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Events());
    Answer();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(CMD));
}

static void SWR023_failed_start_does_not_wait(void)
{
    Bench_SetTransmitResult(E_NOT_OK);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, Bench_Unlock));
    TEST_ASSERT_EQUAL_STRING("TX_FAILED", Bench_LastEvent());
    Bench_SetTransmitResult(E_OK);
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(CMD));
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(3U * TIMEOUT);
    TEST_ASSERT_EQUAL_UINT64(expected, LONG_AFTER);
    expected = (uint64_t)(TIMEOUT - 5U);
    TEST_ASSERT_EQUAL_UINT64(expected, BEFORE_TIMEOUT);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR022_answers_only_within_timeout);
    RUN_TEST(SWR049_jump_before_timeout_is_answered);
    RUN_TEST(SWR022_answers_once);
    RUN_TEST(SWR022_does_not_answer_without_press);
    RUN_TEST(SWR022_command_without_challenge_is_not_sent);
    RUN_TEST(SWR023_gives_up_once_at_timeout);
    RUN_TEST(SWR023_second_press_restarts);
    RUN_TEST(SWR023_failed_start_does_not_wait);
    failed = UNITY_END();
    return failed;
}

/* 生成した Os_CallTask（ecu_a の Bsw_Cfg.c）：番号のとおりの Runnable だけを動かす。
 * 中身は設定から作るので、周期を見る test_os.c の代役では、確かめられない */
#include "Os.h"
#include "Rte.h"
#include "count.h"
#include "unity.h"

#define KEY_RECEIVER (0U) /* config/system.yaml の、ecu_a の Runnable の順 */
#define SPEED_SENDER (1U)
#define REPORT_MOTION (2U)
#define FIRST_UNKNOWN (3U)
#define LAST_NUMBER (255U)
#define NOT_CALLED (0U)
#define CALLED_ONCE (1U)

static void ExpectCalls(uint32_t keyReceiver, uint32_t speedSender, uint32_t reportMotion);
static void number_runs_only_its_own_runnable(void);
static void unknown_number_runs_nothing(void);

static uint32_t KeyReceiverCalls;
static uint32_t SpeedSenderCalls;
static uint32_t ReportMotionCalls;

void KeyReceiver_Step(void)
{
    Count_Up(&KeyReceiverCalls);
}

void SpeedSender_Step(void)
{
    Count_Up(&SpeedSenderCalls);
}

void SpeedSender_ReportMotion(void)
{
    Count_Up(&ReportMotionCalls);
}

static void ExpectCalls(uint32_t keyReceiver, uint32_t speedSender, uint32_t reportMotion)
{
    TEST_ASSERT_EQUAL_UINT32(keyReceiver, KeyReceiverCalls);
    TEST_ASSERT_EQUAL_UINT32(speedSender, SpeedSenderCalls);
    TEST_ASSERT_EQUAL_UINT32(reportMotion, ReportMotionCalls);
}

void setUp(void)
{
    KeyReceiverCalls = 0U;
    SpeedSenderCalls = 0U;
    ReportMotionCalls = 0U;
}

void tearDown(void)
{
}

static void number_runs_only_its_own_runnable(void)
{
    Os_CallTask(KEY_RECEIVER);
    ExpectCalls(CALLED_ONCE, NOT_CALLED, NOT_CALLED);
    Os_CallTask(SPEED_SENDER);
    ExpectCalls(CALLED_ONCE, CALLED_ONCE, NOT_CALLED);
    Os_CallTask(REPORT_MOTION);
    ExpectCalls(CALLED_ONCE, CALLED_ONCE, CALLED_ONCE);
}

static void unknown_number_runs_nothing(void)
{
    Os_CallTask(FIRST_UNKNOWN);
    Os_CallTask(LAST_NUMBER);
    ExpectCalls(NOT_CALLED, NOT_CALLED, NOT_CALLED);
    Os_CallTask(KEY_RECEIVER); /* 断ったあとも、正しい番号は動く */
    ExpectCalls(CALLED_ONCE, NOT_CALLED, NOT_CALLED);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(number_runs_only_its_own_runnable);
    RUN_TEST(unknown_number_runs_nothing);
    failed = UNITY_END();
    return failed;
}

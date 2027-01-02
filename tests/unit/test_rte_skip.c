/* 生成した RTE（ecu_b）の単体テスト。ECU が止まって、周期の番号だけが進んだとき（SWR-049） */
#include "Rte.h"
#include "Rte_Cbk.h"
#include "count.h"
#include "rte_bench.h"
#include "unity.h"

#define LENGTHS (3U) /* 止まる前と、止まる長さの、見本の数 */
#define STARTS (2U)  /* ふつうの番号と、途中で一周する番号 */
#define NO_TICKS (0U)
#define ONE_TICK (1U)
#define RUN_20 (20U) /* 動いた周期の数 */
#define RUN_9 (9U)
#define STOP_20 (20U) /* 止まっていた周期の数 */
#define STOP_30 (30U)
#define STOP_40 (40U)
#define STOP_100 (100U)
#define RUN_19 (19U)

static void Skip(uint32_t count);
static void AssertSkipIsNotSilence(uint32_t start, uint32_t before, uint32_t skipped);
static void SWR051_stopped_time_is_not_silence(void);
static void SWR051_skips_add_up(void);
static void SWR042_stopped_time_ages_the_value(void);
static void SWR051_skip_keeps_lost_and_never(void);
static void SWR007_stopped_time_ages_the_door(void);

static uint32_t Tick;

void setUp(void)
{
    Tick = SOME_TICK;
    RteBench_UseClock(&Tick);
    Rte_Start();
}

void tearDown(void)
{
}

/* ECU が止まっていた。EcuM.c と同じ順に、番号を進めてから知らせる */
static void Skip(uint32_t count)
{
    Count_Advance(&Tick, count);
    Rte_OnCyclesSkipped(count);
}

/* before 周期動き、skipped 周期止まった。動いた合計が49周期までは届いていて、50周期で届かない */
static void AssertSkipIsNotSilence(uint32_t start, uint32_t before, uint32_t skipped)
{
    uint32_t rest;

    rest = LAST_ARRIVED - before;
    Rte_Start();
    Tick = start;
    TEST_ASSERT_EQUAL_UINT8(E_OK, RteBench_Receive(SPEED_3));
    Count_Advance(&Tick, before);
    RteBench_AssertSpeed(E_OK, SPEED_3);
    Skip(skipped);
    RteBench_AssertArrived();
    Count_Advance(&Tick, rest);
    RteBench_AssertArrived();
    Count_Advance(&Tick, ONE_TICK);
    RteBench_AssertSpeed(RTE_E_MAX_AGE_EXCEEDED, VEHICLESPEED_UNKNOWN);
}

/* 止まっていた時間で、正しい相手を疑わない。番号が一周するときも同じ */
static void SWR051_stopped_time_is_not_silence(void)
{
    static const uint32_t before[LENGTHS] = {0U, 20U, LAST_ARRIVED};
    static const uint32_t skipped[LENGTHS] = {1U, SPEED_MAX_AGE, 100U};
    static const uint32_t start[STARTS] = {SOME_TICK, UINT32_MAX - 30U};
    uint32_t i;
    uint32_t j;
    uint32_t k;

    for (i = 0U; i < LENGTHS; i++)
    {
        for (j = 0U; j < LENGTHS; j++)
        {
            for (k = 0U; k < STARTS; k++)
            {
                AssertSkipIsNotSilence(start[k], before[i], skipped[j]);
            }
        }
    }
}

/* 何回止まっても、止まる前に動いた分は残る。0 から数え直すと、本当の故障が隠れる */
static void SWR051_skips_add_up(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, RteBench_Receive(SPEED_3));
    Count_Advance(&Tick, RUN_20);
    Skip(NO_TICKS);
    RteBench_AssertSpeed(E_OK, SPEED_3);
    Skip(STOP_20);
    Count_Advance(&Tick, RUN_20);
    Skip(STOP_30);
    Skip(STOP_40);
    Count_Advance(&Tick, RUN_9);
    RteBench_AssertSpeed(E_OK, VEHICLESPEED_UNKNOWN);
    Count_Advance(&Tick, ONE_TICK);
    RteBench_AssertSpeed(RTE_E_MAX_AGE_EXCEEDED, VEHICLESPEED_UNKNOWN);
}

/* 値の古さには、止まっていた時間も入る。止まる前の「停車中」で解錠しない（SG-004） */
static void SWR042_stopped_time_ages_the_value(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, RteBench_Receive(SPEED_0));
    Count_Advance(&Tick, RUN_19);
    Skip(STOP_30); /* 合わせて49周期。まだ使える */
    RteBench_AssertSpeed(E_OK, SPEED_0);
    Skip(ONE_TICK);
    RteBench_AssertSpeed(E_OK, VEHICLESPEED_UNKNOWN);
}

/* もう届かないと分かっていれば、止まっても変わらない。一度も届いていないことも、変わらない */
static void SWR051_skip_keeps_lost_and_never(void)
{
    Skip(STOP_100);
    RteBench_AssertSpeed(RTE_E_NEVER_RECEIVED, VEHICLESPEED_UNKNOWN);
    TEST_ASSERT_EQUAL_UINT8(E_OK, RteBench_Receive(SPEED_3));
    Count_Advance(&Tick, SPEED_MAX_AGE);
    RteBench_AssertSpeed(RTE_E_MAX_AGE_EXCEEDED, VEHICLESPEED_UNKNOWN);
    Skip(STOP_100);
    RteBench_AssertSpeed(RTE_E_MAX_AGE_EXCEEDED, VEHICLESPEED_UNKNOWN);
    TEST_ASSERT_EQUAL_UINT8(E_OK, RteBench_Receive(SPEED_4));
    RteBench_AssertSpeed(E_OK, SPEED_4);
}

/* ドアの古さには、止まっていた時間も入る。止まる前の「閉」で施錠しない（SG-001） */
static void SWR007_stopped_time_ages_the_door(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Rte_OnIo(DOOR_STATE, DOORSTATE_CLOSED));
    Skip(LAST_VALID_AGE);
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_CLOSED, RteBench_ReadDoor());
    Skip(ONE_TICK);
    TEST_ASSERT_EQUAL_UINT8(DOORSTATE_UNKNOWN, RteBench_ReadDoor());
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR051_stopped_time_is_not_silence);
    RUN_TEST(SWR051_skips_add_up);
    RUN_TEST(SWR042_stopped_time_ages_the_value);
    RUN_TEST(SWR051_skip_keeps_lost_and_never);
    RUN_TEST(SWR007_stopped_time_ages_the_door);
    failed = UNITY_END();
    return failed;
}

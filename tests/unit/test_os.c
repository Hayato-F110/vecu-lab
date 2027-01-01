/* OS の層：周期・順番・時計（自作の版と FreeRTOS の版の、両方で流す）。
 * 失敗を知らせる Unity の仕組みは、別のスレッドからは使えない。本体の中では記録だけして、終わってから確かめる
 */
#include "Bsw_Cfg.h"
#include "Os.h"
#include "Std_Types.h"
#include "unity.h"

#define TICKS (40U)
#define MAX_CALLS (100U)
#define SECOND_PERIOD (2U)
#define TWENTIETH_PERIOD (20U)
#define EXPECTED_CALLS (62U) /* 毎回・2回に1回・20回に1回 */
#define SKIPPED (30U)        /* 300 ms 止まった分 */
#define NO_SKIP (0U)
#define ONE_SKIP (1U)
#define EVERY_TICK (0U)
#define EVERY_SECOND (1U)
#define EVERY_TWENTIETH (2U)

static void constants_agree(void);
static void Record(uint8_t id);
static void CheckNext(uint8_t id, uint32_t tick);
static void EveryTick(void);
static void EverySecond(void);
static void EveryTwentieth(void);
static void body_runs_once_and_returns(void);
static void runs_each_task_at_its_period_in_table_order(void);
static void SWR049_skip_moves_only_the_tick(void);
static void SWR049_skip_wraps_to_zero(void);

static uint8_t Calls[MAX_CALLS]; /* 動いた順に、処理の番号 */
static uint32_t CallTick[MAX_CALLS];
static uint32_t CallCount;
static uint32_t CallsAtZero;
static uint32_t Checked; /* 確かめ終わった記録の数 */
static Std_ReturnType StartResult;

const Os_TaskConfig Os_Tasks[] = {
    {.periodTicks = 1U}, {.periodTicks = SECOND_PERIOD}, {.periodTicks = TWENTIETH_PERIOD}};
const Bsw_EcuConfig Bsw_Ecu = {.taskCount = 3U};

static void Record(uint8_t id)
{
    if (CallCount < MAX_CALLS)
    {
        Calls[CallCount] = id;
        CallTick[CallCount] = Os_GetTick();
        CallCount++;
    }
    else
    {
        /* 表がいっぱい。数が合わないので、下のテストで落ちる */
    }
}

/* 次に確かめる記録が、番号 id の処理で、時刻 tick に動いたか */
static void CheckNext(uint8_t id, uint32_t tick)
{
    TEST_ASSERT_LESS_THAN_UINT32(CallCount, Checked);
    TEST_ASSERT_EQUAL_UINT8(id, Calls[Checked]);
    TEST_ASSERT_EQUAL_UINT32(tick, CallTick[Checked]);
    if (Checked < MAX_CALLS)
    {
        Checked++;
    }
    else
    {
        /* 起きない。上で確かめた */
    }
}

static void EveryTick(void)
{
    Record(EVERY_TICK);
}

static void EverySecond(void)
{
    Record(EVERY_SECOND);
}

static void EveryTwentieth(void)
{
    Record(EVERY_TWENTIETH);
}

/* 生成した Bsw_Cfg.c の代わり */
void Os_CallTask(uint8_t index)
{
    switch (index)
    {
        case 0U:
            EveryTick();
            break;
        case 1U:
            EverySecond();
            break;
        case 2U:
            EveryTwentieth();
            break;
        default:
            /* 表にない番号 */
            break;
    }
}

/* EcuM.c の代わり */
void Os_MainBody(void)
{
    uint32_t i;

    CallsAtZero = CallCount;
    for (i = 0U; i < TICKS; i++)
    {
        Os_AdvanceTick();
        Os_RunTick();
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

static void body_runs_once_and_returns(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, StartResult);
    TEST_ASSERT_EQUAL_UINT32(TICKS, Os_GetTick());
    TEST_ASSERT_EQUAL_UINT32(0U, CallsAtZero); /* 時計が動く前は、どれも動かない */
}

static void runs_each_task_at_its_period_in_table_order(void)
{
    uint32_t i;
    uint32_t tick;
    uint32_t second;    /* 次に EverySecond が動く時刻 */
    uint32_t twentieth; /* 次に EveryTwentieth が動く時刻 */

    TEST_ASSERT_EQUAL_UINT32(EXPECTED_CALLS, CallCount);
    second = SECOND_PERIOD;
    twentieth = TWENTIETH_PERIOD;
    for (i = 0U; i < TICKS; i++)
    {
        tick = i + 1U;
        CheckNext(EVERY_TICK, tick);
        if (tick == second)
        {
            CheckNext(EVERY_SECOND, tick);
            second = tick + SECOND_PERIOD;
        }
        else
        {
            /* EverySecond の周期ではない */
        }
        if (tick == twentieth)
        {
            CheckNext(EVERY_TWENTIETH, tick);
            twentieth = tick + TWENTIETH_PERIOD;
        }
        else
        {
            /* EveryTwentieth の周期ではない */
        }
    }
    TEST_ASSERT_EQUAL_UINT32(CallCount, Checked);
}

/* 番号だけが進み、Runnable は動かない */
static void SWR049_skip_moves_only_the_tick(void)
{
    uint32_t expected;
    uint32_t ran;
    uint32_t now;

    now = Os_GetTick();
    expected = now + SKIPPED;
    ran = CallCount;
    Os_SkipTicks(SKIPPED);
    now = Os_GetTick();
    TEST_ASSERT_EQUAL_UINT32(expected, now);
    Os_SkipTicks(NO_SKIP);
    now = Os_GetTick();
    TEST_ASSERT_EQUAL_UINT32(expected, now);
    TEST_ASSERT_EQUAL_UINT32(ran, CallCount);
}

/* いちばん大きい番号の次は 0。1つずつ進めたときと同じ */
static void SWR049_skip_wraps_to_zero(void)
{
    uint32_t now;
    uint32_t rest;

    now = Os_GetTick();
    rest = UINT32_MAX - now;
    Os_SkipTicks(rest);
    now = Os_GetTick();
    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, now);
    Os_SkipTicks(ONE_SKIP);
    now = Os_GetTick();
    TEST_ASSERT_EQUAL_UINT32(0U, now);
    Os_SkipTicks(UINT32_MAX);
    Os_SkipTicks(SKIPPED);
    now = Os_GetTick();
    TEST_ASSERT_EQUAL_UINT32(SKIPPED - 1U, now);
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(40U + 20U + 2U);
    TEST_ASSERT_EQUAL_UINT64(expected, EXPECTED_CALLS);
}

int main(void)
{
    int failed;

    StartResult = Os_Start();

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(body_runs_once_and_returns);
    RUN_TEST(runs_each_task_at_its_period_in_table_order);
    RUN_TEST(SWR049_skip_moves_only_the_tick);
    RUN_TEST(SWR049_skip_wraps_to_zero);
    failed = UNITY_END();
    return failed;
}

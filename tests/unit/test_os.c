/* OS の層：周期・順番・時計（自作の版と FreeRTOS の版の、両方で流す）。
 * 失敗を知らせる Unity の仕組みは、別のスレッドからは使えない。本体の中では記録だけして、終わってから確かめる
 */
#include "Bsw_Cfg.h"
#include "Os.h"
#include "Std_Types.h"
#include "unity.h"

#define TICKS (40U)
#define MAX_CALLS (100U)

static uint8_t Calls[MAX_CALLS]; /* 動いた順に、処理の番号 */
static uint32_t CallTick[MAX_CALLS];
static uint32_t CallCount;
static uint32_t CallsAtZero;
static Std_ReturnType StartResult;

static void Record(uint8_t id)
{
    if (CallCount < MAX_CALLS)
    {
        Calls[CallCount] = id;
        CallTick[CallCount] = Os_GetTick();
    }
    CallCount++;
}

static void EveryTick(void)
{
    Record(0U);
}

static void EverySecond(void)
{
    Record(1U);
}

static void EveryTwentieth(void)
{
    Record(2U);
}

const Os_TaskConfig Os_Tasks[] = {{.entry = EveryTick, .periodTicks = 1U},
                                  {.entry = EverySecond, .periodTicks = 2U},
                                  {.entry = EveryTwentieth, .periodTicks = 20U}};
const Bsw_EcuConfig Bsw_Ecu = {.taskCount = 3U};

static void Body(void)
{
    CallsAtZero = CallCount;
    for (uint32_t i = 0U; i < TICKS; i++)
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
    uint32_t at = 0U;

    TEST_ASSERT_EQUAL_UINT32(40U + 20U + 2U, CallCount);
    for (uint32_t tick = 1U; tick <= TICKS; tick++)
    {
        TEST_ASSERT_EQUAL_UINT8(0U, Calls[at]);
        TEST_ASSERT_EQUAL_UINT32(tick, CallTick[at]);
        at++;
        if ((tick % 2U) == 0U)
        {
            TEST_ASSERT_EQUAL_UINT8(1U, Calls[at]);
            TEST_ASSERT_EQUAL_UINT32(tick, CallTick[at]);
            at++;
        }
        if ((tick % 20U) == 0U)
        {
            TEST_ASSERT_EQUAL_UINT8(2U, Calls[at]);
            TEST_ASSERT_EQUAL_UINT32(tick, CallTick[at]);
            at++;
        }
    }
    TEST_ASSERT_EQUAL_UINT32(CallCount, at);
}

int main(void)
{
    StartResult = Os_Start(Body);

    UNITY_BEGIN();
    RUN_TEST(body_runs_once_and_returns);
    RUN_TEST(runs_each_task_at_its_period_in_table_order);
    return UNITY_END();
}

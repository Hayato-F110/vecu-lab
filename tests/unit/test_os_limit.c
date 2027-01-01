/* Runnable の数が上限（OS_MAX_TASKS）を超えた設定では、何も動かさない。
 * 超えたまま動くと、タスクの表の外を書く */
#include "Bsw_Cfg.h"
#include "Os.h"
#include "Std_Types.h"
#include "unity.h"

#define TOO_MANY (9U)

static void constants_agree(void);
static void too_many_tasks_do_not_start(void);

static uint32_t Runs;

const Os_TaskConfig Os_Tasks[TOO_MANY] = {{.periodTicks = 1U}};
const Bsw_EcuConfig Bsw_Ecu = {.taskCount = TOO_MANY};

/* Runnable の代わり。起きないはずなので、数だけを数える */
void Os_CallTask(uint8_t index)
{
    (void)index;
    Os_MainBody();
}

/* EcuM.c の代わり */
void Os_MainBody(void)
{
    if (Runs < UINT32_MAX)
    {
        Runs++;
    }
    else
    {
        /* 上限のまま。0 回でないことは分かる */
    }
}

void setUp(void)
{
}

void tearDown(void)
{
}

static void too_many_tasks_do_not_start(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Os_Start());
    TEST_ASSERT_EQUAL_UINT32(0U, Runs);
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(OS_MAX_TASKS + 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, TOO_MANY);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(too_many_tasks_do_not_start);
    failed = UNITY_END();
    return failed;
}

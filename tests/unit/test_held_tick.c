/* どの周期でも、次の周期で保存できたフレームは渡す（SWR-024）。
 * 10 ms と、設定で許すいちばん長い 66 ms の2つを作る（CMakeLists.txt） */
#include "Std_Types.h"
#include "held_bench.h"
#include "unity.h"

static void SWR024_saved_by_next_tick_is_delivered(void);
static void SWR024_update_after_speed_in_same_tick_is_delivered(void);

void setUp(void)
{
    Bench_Start();
}

void tearDown(void)
{
}

/* 設定で許すいちばん長い周期でも、次の周期で保存できたフレームは渡す */
static void SWR024_saved_by_next_tick_is_delivered(void)
{
    ReceiveNew(SPEED, One);
    Complete(SPEED, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());
}

/* 車速と同じ周期に届いた鍵の更新は、車速を渡した次の周期に渡す（SWR-036）。設定で許すどの周期でも替わる */
static void SWR024_update_after_speed_in_same_tick_is_delivered(void)
{
    ReceiveNew(SPEED, One);
    ReceiveUpdate();
    Complete(SPEED, true);
    Complete(UPDATE, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());
    NextTick();
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED:UPDATE ", Bench_Events());
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR024_saved_by_next_tick_is_delivered);
    RUN_TEST(SWR024_update_after_speed_in_same_tick_is_delivered);
    failed = UNITY_END();
    return failed;
}

/* 1周期に呼ぶ処理と、その順番の単体テスト。呼ぶ相手は、リンカーの --wrap で差し替える */
#include <string.h>

#include "EcuM_Input.h"
#include "count.h"
#include "unity.h"

#define CALLS_LENGTH (16U)

static char Calls[CALLS_LENGTH];
static uint32_t Count;

static void Record(char letter);
static void SWR044_every_tick_calls_each_part_once_in_order(void);
void __wrap_Os_AdvanceTick(void);
void __wrap_SecPdu_MainFunction(void);
void __wrap_CanIf_MainFunction(void);
void __wrap_Challenge_MainFunction(void);
void __wrap_Os_RunTick(void);
void __wrap_EcuMOutput_MainFunction(void);

void setUp(void)
{
    (void)memset(Calls, 0, CALLS_LENGTH);
    Count = 0U;
}

void tearDown(void)
{
}

static void Record(char letter)
{
    TEST_ASSERT_LESS_THAN_UINT32(CALLS_LENGTH - 1U, Count);
    Calls[Count] = letter;
    Count_Up(&Count);
}

void __wrap_Os_AdvanceTick(void)
{
    Record('t');
}

void __wrap_SecPdu_MainFunction(void)
{
    Record('s');
}

void __wrap_CanIf_MainFunction(void)
{
    Record('c');
}

void __wrap_Challenge_MainFunction(void)
{
    Record('q');
}

void __wrap_Os_RunTick(void)
{
    Record('r');
}

void __wrap_EcuMOutput_MainFunction(void)
{
    Record('w');
}

/* 時計 t、保存の終わり s、受信 c、問いの期限 q、SWC の処理 r、書けなかった値の出し直し w */
static void SWR044_every_tick_calls_each_part_once_in_order(void)
{
    EcuM_RunOneTick();
    TEST_ASSERT_EQUAL_STRING("tscqrw", Calls);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR044_every_tick_calls_each_part_once_in_order);
    failed = UNITY_END();
    return failed;
}

/* 1周期に呼ぶ処理と、その順番の単体テスト。呼ぶ相手は、リンカーの --wrap で差し替える */
#include <string.h>

#include "EcuM_Input.h"
#include "count.h"
#include "unity.h"

#define CALLS_LENGTH (16U)
#define MARK_TICK ('t')
#define MARK_SECPDU ('s')
#define MARK_CAN ('c')
#define MARK_CHALLENGE ('q')
#define MARK_RUN ('r')
#define MARK_WRITE ('w')

static void Record(char letter);
static void SWR044_every_tick_calls_each_part_once_in_order(void);
void __wrap_Os_AdvanceTick(void);
void __wrap_SecPdu_MainFunction(void);
void __wrap_CanIf_MainFunction(void);
void __wrap_Challenge_MainFunction(void);
void __wrap_Os_RunTick(void);
void __wrap_EcuMOutput_MainFunction(void);

static char Calls[CALLS_LENGTH];
static uint32_t Count;

void setUp(void)
{
    explicit_bzero(Calls, CALLS_LENGTH);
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
    Record(MARK_TICK);
}

void __wrap_SecPdu_MainFunction(void)
{
    Record(MARK_SECPDU);
}

void __wrap_CanIf_MainFunction(void)
{
    Record(MARK_CAN);
}

void __wrap_Challenge_MainFunction(void)
{
    Record(MARK_CHALLENGE);
}

void __wrap_Os_RunTick(void)
{
    Record(MARK_RUN);
}

void __wrap_EcuMOutput_MainFunction(void)
{
    Record(MARK_WRITE);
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

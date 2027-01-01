/* ECU が止まって周期が遅れたときの単体テスト（SWR-049）。時計と入力待ちを、リンカーの --wrap で差し替える。
 * 入力待ちから起きるたびに、時計を Steps の時刻にする。表が終わったら、入力を閉じて終わらせる */
#include <poll.h>
#include <signal.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#include "EcuM.h"
#include "Os.h"
#include "count.h"
#include "unity.h"

#define NS_PER_MS (1000000)
#define MAX_STEPS (20U)
#define TEXT_LENGTH (40U)
#define MARK_RUN ('r')
#define MARK_READ ('i')
#define MARK_EVENT ('e')
#define NO_INPUT (0U)
#define INPUT (1U)
#define INTERRUPTED (2U)
#define CAUGHT_UP (10U)

typedef struct
{
    uint32_t atMs; /* 起きたときの時刻。最初の締め切りからの ms */
    uint8_t kind;
} Step;

static void Record(char letter);
static void Run(const Step *steps, uint32_t count);
static void SWR049_on_time_runs_every_cycle(void);
static void SWR049_99ms_late_catches_up(void);
static void SWR049_100ms_late_skips_cycles(void);
static void SWR049_skips_before_reading(void);
static void SWR049_interrupted_wait_does_not_run_a_cycle(void);
static void SWR049_each_stop_is_reported_once(void);
static void SWR049_early_input_does_not_skip(void);
int __wrap_clock_gettime(clockid_t clock, struct timespec *now);
int __wrap_ppoll(struct pollfd *fds, nfds_t count, const struct timespec *wait, const sigset_t *mask);
uint8_t __wrap_EcuMPrepare_All(uint8_t manual);
uint8_t __wrap_EcuMInput_Read(uint8_t manual);
Std_ReturnType __wrap_Os_Start(void);
void __wrap_Os_RunTick(void);
void __wrap_SecPdu_MainFunction(void);
void __wrap_CanIf_MainFunction(void);
void __wrap_Challenge_MainFunction(void);
void __wrap_EcuMOutput_MainFunction(void);
void __wrap_EcuMOutput_Ready(void);
void __wrap_Dem_Report(const char *event, const char *source);
Std_ReturnType __wrap_NvM_Stop(void);
void __wrap_NvM_Unlock(void);

static const Step *Steps;
static uint32_t StepCount;
static uint32_t Next;
static uint32_t NowMs;
static uint32_t Base; /* 始めたときの周期の番号。番号は、テストをまたいで進む */
static char Letters[TEXT_LENGTH];
static uint32_t Ticks[TEXT_LENGTH]; /* Letters と同じ順の、そのときの周期の番号（Base からの差） */
static uint32_t Count;

void setUp(void)
{
    explicit_bzero(Letters, TEXT_LENGTH);
    Count = 0U;
    Next = 0U;
    NowMs = 0U;
    Base = Os_GetTick();
}

void tearDown(void)
{
}

static void Record(char letter)
{
    if (Count < (TEXT_LENGTH - 1U))
    {
        Letters[Count] = letter;
        Ticks[Count] = Os_GetTick() - Base;
        Count_Up(&Count);
    }
    else
    {
        /* 表がいっぱい。数が合わないので、テストが落ちる */
    }
}

int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
    (void)clock;
    now->tv_sec = 1;
    now->tv_nsec = (long)NowMs * NS_PER_MS;
    return 0;
}

int __wrap_ppoll(struct pollfd *fds, nfds_t count, const struct timespec *wait, const sigset_t *mask)
{
    int result;

    (void)count;
    (void)wait;
    (void)mask;
    result = 0;
    if (Next < StepCount)
    {
        NowMs = Steps[Next].atMs;
        if (Steps[Next].kind == INPUT)
        {
            fds->revents = POLLIN;
            result = 1;
        }
        else if (Steps[Next].kind == INTERRUPTED)
        {
            result = -1;
        }
        else
        {
            /* 時間が来た */
        }
    }
    else
    {
        fds->revents = POLLIN; /* 終わりの合図 */
        result = 1;
    }
    Count_Up(&Next);
    return result;
}

uint8_t __wrap_EcuMPrepare_All(uint8_t manual)
{
    (void)manual;
    return TRUE;
}

uint8_t __wrap_EcuMInput_Read(uint8_t manual)
{
    uint8_t running;

    (void)manual;
    running = FALSE;
    if (Next <= StepCount)
    {
        Record(MARK_READ);
        running = TRUE;
    }
    else
    {
        /* 表が終わった */
    }
    return running;
}

Std_ReturnType __wrap_Os_Start(void)
{
    Os_MainBody();
    return E_OK;
}

void __wrap_Os_RunTick(void)
{
    Record(MARK_RUN);
}

void __wrap_SecPdu_MainFunction(void)
{
}

void __wrap_CanIf_MainFunction(void)
{
}

void __wrap_Challenge_MainFunction(void)
{
}

void __wrap_EcuMOutput_MainFunction(void)
{
}

void __wrap_EcuMOutput_Ready(void)
{
}

void __wrap_Dem_Report(const char *event, const char *source)
{
    int difference;

    (void)source;
    difference = strcmp(event, "CYCLES_SKIPPED");
    if (difference == 0)
    {
        Record(MARK_EVENT);
    }
    else
    {
        Record('?');
    }
}

Std_ReturnType __wrap_NvM_Stop(void)
{
    return E_OK;
}

void __wrap_NvM_Unlock(void)
{
}

static void Run(const Step *steps, uint32_t count)
{
    static char name[] = "ecu_b";
    static char *arguments[] = {name, NULL};
    Std_ReturnType result;

    Steps = steps;
    StepCount = count;
    result = EcuM_Run(arguments);
    TEST_ASSERT_EQUAL_UINT8(E_OK, result);
}

static void SWR049_on_time_runs_every_cycle(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {10U, NO_INPUT}, {20U, NO_INPUT}};
    static const uint32_t ticks[] = {1U, 2U, 3U};

    Run(steps, 3U);
    TEST_ASSERT_EQUAL_STRING("rrr", Letters);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, Ticks, 3U);
}

/* 2回目の締め切り（10 ms）から 99 ms 遅れた。10 ms〜100 ms の10周期を、続けて動かして追いつく */
static void SWR049_99ms_late_catches_up(void)
{
    static Step steps[CAUGHT_UP + 1U];
    uint32_t i;

    steps[0] = (Step){0U, NO_INPUT};
    for (i = 1U; i <= CAUGHT_UP; i++)
    {
        steps[i] = (Step){109U, NO_INPUT};
    }
    Run(steps, CAUGHT_UP + 1U);
    TEST_ASSERT_EQUAL_STRING("rrrrrrrrrrr", Letters);
    TEST_ASSERT_EQUAL_UINT32(CAUGHT_UP + 1U, Ticks[CAUGHT_UP]);
}

/* 2回目の締め切り（10 ms）から 100 ms 遅れた。10 ms〜110 ms の11周期を動かさず、番号だけを進める。
 * 次の周期は、ずっと動いていたときと同じ番号（120 ms は13番）になる */
static void SWR049_100ms_late_skips_cycles(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {110U, NO_INPUT}, {120U, NO_INPUT}, {130U, NO_INPUT}};
    static const uint32_t ticks[] = {1U, 12U, 13U, 14U};

    Run(steps, 4U);
    TEST_ASSERT_EQUAL_STRING("rerr", Letters);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, Ticks, 4U);
}

/* たまっていた入力には、進めたあとの番号が付く */
static void SWR049_skips_before_reading(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {310U, INPUT}, {311U, INPUT}, {320U, NO_INPUT}};
    static const uint32_t ticks[] = {1U, 32U, 32U, 32U, 33U};

    Run(steps, 4U);
    TEST_ASSERT_EQUAL_STRING("reiir", Letters);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, Ticks, 5U);
}

/* 合図で待ちが中断し、まだ何も読んでいないときに、周期を動かさない */
static void SWR049_interrupted_wait_does_not_run_a_cycle(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {310U, INTERRUPTED}, {310U, INPUT}, {320U, NO_INPUT}};

    Run(steps, 4U);
    TEST_ASSERT_EQUAL_STRING("reir", Letters);
}

static void SWR049_each_stop_is_reported_once(void)
{
    static const Step steps[] = {{0U, NO_INPUT},   {210U, NO_INPUT}, {220U, NO_INPUT},
                                 {430U, NO_INPUT}, {440U, NO_INPUT}, {450U, NO_INPUT}};
    static const uint32_t ticks[] = {1U, 22U, 23U, 44U, 45U, 46U};

    Run(steps, 6U);
    TEST_ASSERT_EQUAL_STRING("rererr", Letters);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, Ticks, 6U);
}

/* 締め切りの前に入力で起きたときは、遅れていない */
static void SWR049_early_input_does_not_skip(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {5U, INPUT}, {10U, NO_INPUT}};
    static const uint32_t ticks[] = {1U, 1U, 2U};

    Run(steps, 3U);
    TEST_ASSERT_EQUAL_STRING("rir", Letters);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, Ticks, 3U);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR049_on_time_runs_every_cycle);
    RUN_TEST(SWR049_99ms_late_catches_up);
    RUN_TEST(SWR049_100ms_late_skips_cycles);
    RUN_TEST(SWR049_skips_before_reading);
    RUN_TEST(SWR049_interrupted_wait_does_not_run_a_cycle);
    RUN_TEST(SWR049_each_stop_is_reported_once);
    RUN_TEST(SWR049_early_input_does_not_skip);
    failed = UNITY_END();
    return failed;
}

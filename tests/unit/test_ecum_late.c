/* ECU が止まって周期が遅れたときの単体テスト（SWR-049）。時計と入力待ちを、リンカーの --wrap で差し替える。
 * 入力待ちから起きるたびに、時計を表（Script）の時刻にする。END まで来たら、終わりの合図を読ませる */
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
#define MARKS_LENGTH (40U)
#define PROGRAM_LENGTH (1U)
#define MARKS_LIMIT (39U) /* 終わりの 0 を残す */
#define SECOND_MARK (1U)
#define THIRD_MARK (2U)
#define MARK_RUN ('r')
#define MARK_READ ('i')
#define MARK_EVENT ('e')
#define MARK_OTHER ('?')
#define SKIPPED_EVENT ("CYCLES_SKIPPED")
#define SAME_TEXT (0)
#define NO_INPUT (0U)
#define INPUT (1U)
#define INTERRUPTED (2U)
#define END (3U)
#define CAUGHT_UP (10U)   /* 追いつくために、続けて動かす周期の数 */
#define LATE_STEPS (11U)  /* 遅れる前の1回と、追いつく分 */
#define LATE_LENGTH (12U) /* END も入れた長さ */
#define LATE_99 (109U)    /* 2回目の締め切り（10 ms）から 99 ms あと */
/* 5 ms から読み始めて、2回目の締め切りから 99・100・195 ms あとに読み終える */
#define READ_END_99 (109U)
#define READ_END_100 (110U)
#define READ_END_195 (205U)

typedef struct
{
    uint32_t atMs; /* 起きたときの時刻。最初の締め切りからの ms */
    uint8_t kind;
} Step;

static void Record(char letter);
static void Run(const Step *steps);
static void SWR049_on_time_runs_every_cycle(void);
static void SWR049_99ms_late_catches_up(void);
static void SWR049_100ms_late_skips_cycles(void);
static void SWR049_long_stop_skips_up_to_1s(void);
static void SWR049_skips_before_reading(void);
static void SWR049_interrupted_wait_does_not_run_a_cycle(void);
static void SWR049_each_stop_is_reported_once(void);
static void SWR049_early_input_does_not_skip(void);
static void SWR049_stop_while_reading_does_not_run_a_cycle(void);
static void SWR051_skipped_count_is_told_before_reading(void);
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
void __wrap_Rte_OnCyclesSkipped(uint32_t count);
Std_ReturnType __wrap_NvM_Stop(void);
void __wrap_NvM_Unlock(void);

static char ProgramName[PROGRAM_LENGTH]; /* 空の名前。EcuM_Run は、使い方を出すときにだけ読む */
static char *const Arguments[] = {ProgramName, NULL};
static const Step *Script;
static uint32_t Next; /* Script の、次に使う行 */
static uint8_t Ended;
static uint32_t NowMs;
static uint32_t ReadEndMs; /* 次に入力を読み終える時刻。0 なら、読む間に止まらない */
static uint32_t Base;      /* 始めたときの周期の番号。番号は、テストをまたいで進む */
static char Marks[MARKS_LENGTH];
static uint32_t MarkTicks[MARKS_LENGTH]; /* Marks と同じ順の、そのときの周期の番号（Base からの差） */
static uint32_t MarkCount;
static uint32_t ToldTimes;   /* 飛ばした数を、RTE に知らせた回数 */
static uint32_t ToldCount;   /* 最後に知らせた数 */
static uint32_t ToldTick;    /* そのときの周期の番号（Base からの差） */
static uint32_t MarksAtTold; /* そのときまでに記録した印の数。入力を読む前かを見る */
static Step LateSteps[LATE_LENGTH];

void setUp(void)
{
    explicit_bzero(Marks, MARKS_LENGTH);
    MarkCount = 0U;
    ToldTimes = 0U;
    ToldCount = 0U;
    ToldTick = 0U;
    MarksAtTold = 0U;
    Next = 0U;
    Ended = FALSE;
    NowMs = 0U;
    ReadEndMs = 0U;
    Base = Os_GetTick();
}

void tearDown(void)
{
}

static void Record(char letter)
{
    uint32_t now;

    now = Os_GetTick();
    if (MarkCount < MARKS_LIMIT)
    {
        Marks[MarkCount] = letter;
        MarkTicks[MarkCount] = now - Base;
        Count_Up(&MarkCount);
    }
    else
    {
        /* 表がいっぱい。数が合わないので、テストが落ちる */
    }
}

int __wrap_clock_gettime(clockid_t clock, struct timespec *now)
{
    int result;

    (void)clock;
    TEST_ASSERT_NOT_NULL(now);
    now->tv_sec = 1;
    now->tv_nsec = (long)NowMs * NS_PER_MS; /* 1秒を超えてもよい。読む側は足すだけ */
    result = 0;
    return result;
}

int __wrap_ppoll(struct pollfd *fds, nfds_t count, const struct timespec *wait, const sigset_t *mask)
{
    int result;

    (void)count;
    (void)wait;
    (void)mask;
    TEST_ASSERT_NOT_NULL(fds);
    result = 0;
    if (Script[Next].kind == END)
    {
        Ended = TRUE; /* 時計は動かさない */
        fds->revents = POLLIN;
        result = 1;
    }
    else
    {
        NowMs = Script[Next].atMs;
        if (Script[Next].kind == INPUT)
        {
            fds->revents = POLLIN;
            result = 1;
        }
        else if (Script[Next].kind == INTERRUPTED)
        {
            result = -1;
        }
        else
        {
            /* 時間が来た */
        }
        Count_Up(&Next);
    }
    return result;
}

uint8_t __wrap_EcuMPrepare_All(uint8_t manual)
{
    uint8_t ready;

    (void)manual;
    ready = TRUE;
    return ready;
}

uint8_t __wrap_EcuMInput_Read(uint8_t manual)
{
    uint8_t running;

    (void)manual;
    running = FALSE;
    if (Ended == FALSE)
    {
        Record(MARK_READ);
        if (ReadEndMs > NowMs)
        {
            NowMs = ReadEndMs;
        }
        else
        {
            /* 止まらない */
        }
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
    Std_ReturnType result;

    Os_MainBody();
    result = E_OK;
    return result;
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
    TEST_ASSERT_NOT_NULL(event);
    difference = strcmp(event, SKIPPED_EVENT);
    if (difference == SAME_TEXT)
    {
        Record(MARK_EVENT);
    }
    else
    {
        Record(MARK_OTHER);
    }
}

void __wrap_Rte_OnCyclesSkipped(uint32_t count)
{
    uint32_t now;

    now = Os_GetTick();
    Count_Up(&ToldTimes);
    ToldCount = count;
    ToldTick = now - Base;
    MarksAtTold = MarkCount;
}

Std_ReturnType __wrap_NvM_Stop(void)
{
    Std_ReturnType result;

    result = E_OK;
    return result;
}

void __wrap_NvM_Unlock(void)
{
}

static void Run(const Step *steps)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(steps);
    Script = steps;
    result = EcuM_Run(Arguments);
    TEST_ASSERT_EQUAL_UINT8(E_OK, result);
}

static void SWR049_on_time_runs_every_cycle(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {10U, NO_INPUT}, {20U, NO_INPUT}, {0U, END}};
    static const uint32_t ticks[] = {1U, 2U, 3U};

    Run(steps);
    TEST_ASSERT_EQUAL_STRING("rrr", Marks);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, MarkTicks, 3U);
}

/* 2回目の締め切り（10 ms）から 99 ms 遅れた。10 ms〜100 ms の10周期を、続けて動かして追いつく */
static void SWR049_99ms_late_catches_up(void)
{
    uint32_t i;

    LateSteps[0] = (Step){0U, NO_INPUT};
    for (i = 1U; i < LATE_STEPS; i++)
    {
        LateSteps[i] = (Step){LATE_99, NO_INPUT};
    }
    LateSteps[LATE_STEPS] = (Step){LATE_99, END};
    Run(LateSteps);
    TEST_ASSERT_EQUAL_STRING("rrrrrrrrrrr", Marks);
    TEST_ASSERT_EQUAL_UINT32(LATE_STEPS, MarkTicks[CAUGHT_UP]);
}

/* 2回目の締め切り（10 ms）から 100 ms 遅れた。10 ms〜110 ms の11周期を動かさず、番号だけを進める。
 * 次の周期は、ずっと動いていたときと同じ番号（120 ms は13番）になる */
static void SWR049_100ms_late_skips_cycles(void)
{
    static const Step steps[] = {
        {0U, NO_INPUT}, {110U, NO_INPUT}, {120U, NO_INPUT}, {130U, NO_INPUT}, {0U, END}};
    static const uint32_t ticks[] = {1U, 12U, 13U, 14U};

    Run(steps);
    TEST_ASSERT_EQUAL_STRING("rerr", Marks);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, MarkTicks, 4U);
}

/* 1秒で打ち切る。2回目の締め切り（10 ms）から 980 ms は99周期、990 ms からは、どれだけ止まっても100周期。
 * 最後は約49日 */
static void SWR049_long_stop_skips_up_to_1s(void)
{
    static const Step almost[] = {{0U, NO_INPUT}, {990U, NO_INPUT}, {0U, END}};
    static const Step just[] = {{0U, NO_INPUT}, {1000U, NO_INPUT}, {0U, END}};
    static const Step over[] = {{0U, NO_INPUT}, {1010U, NO_INPUT}, {1020U, NO_INPUT}, {0U, END}};
    static const Step days[] = {{0U, NO_INPUT}, {UINT32_MAX, NO_INPUT}, {0U, END}};

    Run(almost);
    TEST_ASSERT_EQUAL_UINT32(1U + 99U, MarkTicks[SECOND_MARK]);
    setUp();
    Run(just);
    TEST_ASSERT_EQUAL_UINT32(1U + 100U, MarkTicks[SECOND_MARK]);
    setUp();
    Run(over);
    TEST_ASSERT_EQUAL_STRING("rer", Marks);
    TEST_ASSERT_EQUAL_UINT32(1U + 100U, MarkTicks[SECOND_MARK]);
    TEST_ASSERT_EQUAL_UINT32(1U + 101U, MarkTicks[THIRD_MARK]);
    setUp();
    Run(days);
    TEST_ASSERT_EQUAL_STRING("re", Marks);
    TEST_ASSERT_EQUAL_UINT32(1U + 100U, MarkTicks[SECOND_MARK]);
}

/* たまっていた入力には、進めたあとの番号が付く */
static void SWR049_skips_before_reading(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {310U, INPUT}, {311U, INPUT}, {320U, NO_INPUT}, {0U, END}};
    static const uint32_t ticks[] = {1U, 32U, 32U, 32U, 33U};

    Run(steps);
    TEST_ASSERT_EQUAL_STRING("reiir", Marks);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, MarkTicks, 5U);
}

/* 合図で待ちが中断し、まだ何も読んでいないときに、周期を動かさない */
static void SWR049_interrupted_wait_does_not_run_a_cycle(void)
{
    static const Step steps[] = {
        {0U, NO_INPUT}, {310U, INTERRUPTED}, {310U, INPUT}, {320U, NO_INPUT}, {0U, END}};

    Run(steps);
    TEST_ASSERT_EQUAL_STRING("reir", Marks);
}

static void SWR049_each_stop_is_reported_once(void)
{
    static const Step steps[] = {{0U, NO_INPUT},   {210U, NO_INPUT}, {220U, NO_INPUT}, {430U, NO_INPUT},
                                 {440U, NO_INPUT}, {450U, NO_INPUT}, {0U, END}};
    static const uint32_t ticks[] = {1U, 22U, 23U, 44U, 45U, 46U};

    Run(steps);
    TEST_ASSERT_EQUAL_STRING("rererr", Marks);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, MarkTicks, 6U);
}

/* 締め切りの前に入力で起きたときは、遅れていない */
static void SWR049_early_input_does_not_skip(void)
{
    static const Step steps[] = {{0U, NO_INPUT}, {5U, INPUT}, {10U, NO_INPUT}, {0U, END}};
    static const uint32_t ticks[] = {1U, 1U, 2U};

    Run(steps);
    TEST_ASSERT_EQUAL_STRING("rir", Marks);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, MarkTicks, 3U);
}

/* 遅れを見たあと、入力を読んでいる間に止まった。読んだ値は古いので、周期を動かさずに、遅れを見直す。
 * 2回目の締め切り（10 ms）から 99 ms 遅れなら動かし、100 ms 遅れなら動かさない */
static void SWR049_stop_while_reading_does_not_run_a_cycle(void)
{
    static const Step end[] = {{0U, NO_INPUT}, {5U, INPUT}, {0U, END}};
    static const Step resumed[] = {
        {0U, NO_INPUT}, {5U, INPUT}, {205U, NO_INPUT}, {215U, NO_INPUT}, {0U, END}};
    static const uint32_t ticks[] = {1U, 1U, 21U, 22U};

    ReadEndMs = READ_END_99;
    Run(end);
    TEST_ASSERT_EQUAL_STRING("rir", Marks);
    setUp();
    ReadEndMs = READ_END_100;
    Run(end);
    TEST_ASSERT_EQUAL_STRING("rie", Marks);
    setUp();
    ReadEndMs = READ_END_195;
    Run(resumed);
    TEST_ASSERT_EQUAL_STRING("rier", Marks);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(ticks, MarkTicks, 4U);
}

/* 番号を進めた数を、進めた直後・入力を読む前に、1回だけ RTE に知らせる。
 * 読んだあとだと、今届いた値の時刻が未来になる。100 ms 未満の遅れでは知らせない */
static void SWR051_skipped_count_is_told_before_reading(void)
{
    static const Step small[] = {{0U, NO_INPUT}, {LATE_99, INPUT}, {0U, END}};
    static const Step late[] = {{0U, NO_INPUT}, {110U, INPUT}, {0U, END}};
    static const Step cut[] = {{0U, NO_INPUT}, {5000U, INPUT}, {0U, END}};

    Run(small);
    TEST_ASSERT_EQUAL_UINT32(0U, ToldTimes);
    setUp();
    Run(late);
    TEST_ASSERT_EQUAL_STRING("rei", Marks);
    TEST_ASSERT_EQUAL_UINT32(1U, ToldTimes);
    TEST_ASSERT_EQUAL_UINT32(11U, ToldCount);
    TEST_ASSERT_EQUAL_UINT32(1U + 11U, ToldTick);
    TEST_ASSERT_LESS_THAN_UINT32(THIRD_MARK + 1U, MarksAtTold);
    setUp();
    Run(cut);
    TEST_ASSERT_EQUAL_UINT32(1U, ToldTimes);
    TEST_ASSERT_EQUAL_UINT32(100U, ToldCount);
    TEST_ASSERT_EQUAL_UINT32(1U + 100U, ToldTick);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR049_on_time_runs_every_cycle);
    RUN_TEST(SWR049_99ms_late_catches_up);
    RUN_TEST(SWR049_100ms_late_skips_cycles);
    RUN_TEST(SWR049_long_stop_skips_up_to_1s);
    RUN_TEST(SWR049_skips_before_reading);
    RUN_TEST(SWR049_interrupted_wait_does_not_run_a_cycle);
    RUN_TEST(SWR049_each_stop_is_reported_once);
    RUN_TEST(SWR049_early_input_does_not_skip);
    RUN_TEST(SWR049_stop_while_reading_does_not_run_a_cycle);
    RUN_TEST(SWR051_skipped_count_is_told_before_reading);
    failed = UNITY_END();
    return failed;
}

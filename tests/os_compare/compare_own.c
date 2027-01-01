/* 自作の版：EcuM と同じく「前の締め切り＋周期」で起き、処理を順に呼ぶ */
#include "compare.h"

#include <time.h>

#define NS_PER_US (1000U)
#define MAX_TICKS (100000U) /* くり返しの上限。測り終えたあとの残りは、何もしない */
#define TEXT_PERIOD ("周期")
#define TEXT_PRIORITY ("優先度")
#define TEXT_NO_LOCK ("排他なし")

static void SleepUntil(uint64_t deadline);
static void RunTick(uint8_t isLong);
static void MeasurePeriod(uint8_t withLong);

static const struct timespec NoTime = {.tv_sec = 0};
static volatile uint32_t Shared;

/* 早く起きても、間隔の記録に出る */
static void SleepUntil(uint64_t deadline)
{
    static struct timespec rest;
    uint64_t now;

    now = Compare_NowUs();
    if (deadline > now)
    {
        rest.tv_sec = 0;
        rest.tv_nsec = (long)((deadline - now) * NS_PER_US);
        (void)nanosleep(&rest, NULL); /* 途中で起こされても、間隔の記録に出る */
    }
    else
    {
        /* 遅れている。すぐに動かす */
    }
    rest = NoTime;
}

static void RunTick(uint8_t isLong)
{
    Compare_Short();
    if (isLong == TRUE)
    {
        Compare_Work(LONG_US);
    }
    else
    {
        /* 長い処理の番ではない */
    }
}

static void MeasurePeriod(uint8_t withLong)
{
    uint32_t tick;
    uint32_t sinceLong; /* 長い処理からの周期の数 */
    uint32_t lastWait;  /* 次の周期に、長い処理を動かす数 */
    uint8_t isLong;
    uint64_t deadline;
    uint8_t done;

    deadline = Compare_NowUs();
    sinceLong = 0U;
    lastWait = LONG_EVERY - 1U;
    isLong = withLong; /* 長い処理があれば、最初の周期に動かす */
    Compare_StartShort();
    for (tick = 0U; tick < MAX_TICKS; tick++)
    {
        done = Compare_IsDone();
        if (done == FALSE)
        {
            SleepUntil(deadline);
            RunTick(isLong);
            deadline = deadline + PERIOD_US;
            if (sinceLong < lastWait)
            {
                sinceLong++;
                isLong = FALSE;
            }
            else
            {
                sinceLong = 0U;
                isLong = withLong;
            }
        }
        else
        {
            /* 測り終えた */
        }
    }
}

void Compare_RunAll(void)
{
    uint32_t i;
    uint32_t value;

    MeasurePeriod(FALSE);
    Compare_Report(TEXT_PERIOD);
    MeasurePeriod(TRUE);
    Compare_Report(TEXT_PRIORITY);
    Shared = 0U;
    for (i = 0U; i < ADDITIONS; i++)
    {
        value = Shared;
        Compare_Work(SLOW_ADD_US);
        Shared = value + 1U;
        Shared = Shared + 1U; /* 速い処理は、遅い処理が終わってから動く */
    }
    value = Shared;
    Compare_ReportSum(TEXT_NO_LOCK, value);
}

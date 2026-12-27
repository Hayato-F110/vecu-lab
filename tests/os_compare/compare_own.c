/* 自作の版：EcuM と同じく「前の締め切り＋周期」で起き、処理を順に呼ぶ */
#include "compare.h"

#include <time.h>

#define NS_PER_US (1000U)
#define MAX_TICKS (100000U) /* くり返しの上限。測り終えたあとの残りは、何もしない */

static void SleepUntil(uint64_t deadline);
static void RunTick(uint32_t untilLong);
static void MeasurePeriod(bool withLong);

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
}

static void RunTick(uint32_t untilLong)
{
    Compare_Short();
    if (untilLong == 0U)
    {
        Compare_Work(LONG_US);
    }
    else
    {
        /* 長い処理の番ではない */
    }
}

static void MeasurePeriod(bool withLong)
{
    uint32_t tick;
    uint32_t untilLong;
    uint64_t deadline;
    bool done;

    deadline = Compare_NowUs();
    untilLong = 1U - (uint32_t)withLong; /* 長い処理がなければ、0 にならない */
    Compare_StartShort();
    for (tick = 0U; tick < MAX_TICKS; tick++)
    {
        done = Compare_IsDone();
        if (done == false)
        {
            SleepUntil(deadline);
            RunTick(untilLong);
            deadline = deadline + PERIOD_US;
            if (withLong == false)
            {
                /* 長い処理はない */
            }
            else if (untilLong == 0U)
            {
                untilLong = LONG_EVERY - 1U;
            }
            else
            {
                untilLong -= 1U;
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
    static volatile uint32_t shared;
    uint32_t i;
    uint32_t value;

    MeasurePeriod(false);
    Compare_Report("周期");
    MeasurePeriod(true);
    Compare_Report("優先度");
    shared = 0U;
    for (i = 0U; i < ADDITIONS; i++)
    {
        value = shared;
        Compare_Work(SLOW_ADD_US);
        shared = value + 1U;
        shared = shared + 1U; /* 速い処理は、遅い処理が終わってから動く */
    }
    value = shared;
    Compare_ReportSum("排他なし", value);
}

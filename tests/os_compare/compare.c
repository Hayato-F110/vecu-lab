/* 自作の版と FreeRTOS の版の違いを測る。合否は付けない。流し方は tools/os_compare.sh
 * 同じ3つの仕事を、compare_own.c（自作の版）と compare_freertos.c で動かす。
 *   1 周期のばらつき：10 ms の処理だけを動かす
 *   2 優先度：10 ms の処理と一緒に、200 ms ごとに 50 ms かかる処理を動かす
 *   3 排他：遅い処理が、数を「読む・待つ・書く」の間に、速い処理が同じ数を増やす */
#include "compare.h"

#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define MAX_RUNS (10000U)
#define DEFAULT_RUNS (1000U)
#define US_PER_S (1000000U)
/* 割り算と小数を使わずに割る。掛けてから、右へずらす（2^38 / 1000 と 2^37 / 100 を切り上げた数）。
 * 正しい範囲は tests/ci/test_os_compare_numbers.py が確かめる */
#define THOUSANDTH_MULTIPLIER (274877907U)
#define THOUSANDTH_SHIFT (38U)
#define HUNDREDTH_MULTIPLIER (1374389535U)
#define HUNDREDTH_SHIFT (37U)
#define MOST (99U) /* 「間隔の99%がこれ以下」 */
#define DECIMAL (10)
#define RUNS_ARGUMENT (1) /* 回数を書く、引数の番号 */
#define FEWEST_RUNS (1U)
#define DONE (0)
#define SHORTEST (0U) /* 並べ替えたあとの、いちばん短い間隔の番号 */
#define BAD_RUNS (2)
#define GAPS_FORMAT                                                                                          \
    ("%s 回数=%u 間隔us 最小=%lu 中央=%lu 99%%=%lu 最大=%lu 予定からの遅れus 最大=%lu 最後=%lu\n")
#define SUM_FORMAT ("%s 期待=%u 結果=%u\n")
#define RUNS_FORMAT ("回数は 1〜%u\n")

static uint64_t ToUs(struct timespec time);
static int IsLater(const void *a, const void *b);
static uint64_t Lateness(uint32_t run);
static void PrintGaps(const char *name, uint64_t worst, uint64_t late);

static uint64_t Start[MAX_RUNS + 1U];
static uint64_t Gaps[MAX_RUNS];
static uint32_t Runs;
static const struct timespec NoTime = {.tv_sec = 0};
static uint32_t Wanted;

static uint64_t ToUs(struct timespec time)
{
    uint64_t part; /* 1秒に満たない分 */
    uint64_t result;

    part = ((uint64_t)time.tv_nsec * THOUSANDTH_MULTIPLIER) >> THOUSANDTH_SHIFT;
    result = ((uint64_t)time.tv_sec * US_PER_S) + part;
    return result;
}

uint64_t Compare_NowUs(void)
{
    static struct timespec now;
    uint64_t result;

    (void)clock_gettime(CLOCK_MONOTONIC, &now); /* 失敗しない（時計の種類は固定） */
    result = ToUs(now);
    now = NoTime;
    return result;
}

void Compare_Work(uint64_t us)
{
    uint64_t end;
    uint64_t now;

    now = Compare_NowUs();
    end = now + us;
    for (now = Compare_NowUs(); now < end; now = Compare_NowUs())
    {
        /* 時間が過ぎるまで、時刻を読み続ける */
    }
}

void Compare_StartShort(void)
{
    Runs = 0U;
}

void Compare_Short(void)
{
    /* Compare_NowUs は使わない。読んでいる途中の遅い処理に割り込むので、作業用の値を分ける */
    static struct timespec now;

    if (Runs <= Wanted)
    {
        (void)clock_gettime(CLOCK_MONOTONIC, &now); /* 同上 */
        Start[Runs] = ToUs(now);
        Runs++;
    }
    else
    {
        /* もう十分に測った */
    }
    now = NoTime;
}

uint8_t Compare_IsDone(void)
{
    uint8_t done;

    if (Runs > Wanted)
    {
        done = TRUE;
    }
    else
    {
        done = FALSE;
    }
    return done;
}

/* qsort に渡す、大小の比べ方 */
static int IsLater(const void *a, const void *b)
{
    int result;
    uint64_t x;
    uint64_t y;

    result = 0;
    if ((a != NULL) && (b != NULL))
    {
        x = *(const uint64_t *)a;
        y = *(const uint64_t *)b;
        if (x > y)
        {
            result = 1;
        }
        else if (x < y)
        {
            result = -1;
        }
        else
        {
            /* 同じ */
        }
    }
    else
    {
        /* 起きない。qsort は、表の中の場所を渡す */
    }
    return result;
}

/* run 回目の、予定の時刻からの遅れ。予定より早ければ 0 */
static uint64_t Lateness(uint32_t run)
{
    uint64_t planned;
    uint64_t late;

    planned = Start[0] + ((uint64_t)run * PERIOD_US);
    late = 0U;
    if (Start[run] > planned)
    {
        late = Start[run] - planned;
    }
    else
    {
        /* 遅れていない */
    }
    return late;
}

static void PrintGaps(const char *name, uint64_t worst, uint64_t late)
{
    uint32_t middle;
    uint32_t most;
    uint32_t last;
    size_t size;

    if (name == NULL)
    {
        abort(); /* 呼ぶ側の誤り */
    }
    else
    {
        /* 正しく呼ばれた */
    }
    size = sizeof(Gaps[0]);
    qsort(Gaps, Wanted, size, &IsLater);
    middle = Wanted >> 1U;
    last = Wanted - 1U;
    most = (uint32_t)(((uint64_t)Wanted * MOST * HUNDREDTH_MULTIPLIER) >> HUNDREDTH_SHIFT);
    (void)printf(GAPS_FORMAT, name, Wanted, Gaps[SHORTEST], Gaps[middle], Gaps[most], Gaps[last], worst,
                 late);
    (void)fflush(stdout); /* 出なければ、結果の行がないので分かる */
}

void Compare_Report(const char *name)
{
    uint32_t i;
    uint32_t next;
    uint64_t late;
    uint64_t worst;

    if (name != NULL)
    {
        worst = 0U;
        late = 0U;
        for (i = 0U; i < Wanted; i++)
        {
            next = i + 1U;
            Gaps[i] = Start[next] - Start[i];
            late = Lateness(next);
            if (late > worst)
            {
                worst = late;
            }
            else
            {
                /* いちばん遅い回ではない */
            }
        }
        PrintGaps(name, worst, late);
    }
    else
    {
        abort(); /* 呼ぶ側の誤り */
    }
}

void Compare_ReportSum(const char *name, uint32_t sum)
{
    uint32_t expected;

    expected = ADDITIONS + ADDITIONS; /* 2つの処理が、同じ回数ずつ増やす */
    if (name != NULL)
    {
        (void)printf(SUM_FORMAT, name, expected, sum);
        (void)fflush(stdout); /* 出なければ、結果の行がないので分かる */
    }
    else
    {
        abort(); /* 呼ぶ側の誤り */
    }
}

int main(int argc, char *argv[])
{
    int result;

    result = DONE;
    Wanted = DEFAULT_RUNS;
    if ((argv != NULL) && (argc > RUNS_ARGUMENT))
    {
        Wanted = (uint32_t)strtoul(argv[RUNS_ARGUMENT], NULL, DECIMAL);
    }
    else
    {
        /* 既定の回数 */
    }
    if ((Wanted < FEWEST_RUNS) || (Wanted > MAX_RUNS))
    {
        result = BAD_RUNS;
    }
    else
    {
        Compare_RunAll();
    }
    if (result != DONE)
    {
        (void)fprintf(stderr, RUNS_FORMAT, MAX_RUNS); /* 終わりの番号でも分かる */
    }
    else
    {
        /* 測り終えた */
    }
    return result;
}

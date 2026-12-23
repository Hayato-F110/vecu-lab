/* 自作の版と FreeRTOS の版の違いを測る。合否は付けない。流し方は tools/os_compare.sh
 * 同じ3つの仕事を、OS_FREERTOS を付けて作った版と、付けない版で動かす。
 *   1 周期のばらつき：10 ms の処理だけを動かす
 *   2 優先度：10 ms の処理と一緒に、200 ms ごとに 50 ms かかる処理を動かす
 *   3 排他：遅い処理が、数を「読む・待つ・書く」の間に、速い処理が同じ数を増やす */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifdef OS_FREERTOS
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"
#endif

#define PERIOD_US (10000)
#define MAX_RUNS (10000)
#define LONG_EVERY (20)
#define LONG_US (50000)
#define ADDITIONS (100)

static int64_t Start[MAX_RUNS + 1];
static int Runs;
static int Wanted;
static volatile int Shared;

static int64_t NowUs(void)
{
    struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    return ((int64_t)now.tv_sec * 1000000) + (now.tv_nsec / 1000);
}

/* CPU を使い続ける。眠ると、ほかの処理に譲ってしまう */
static void Work(int64_t us)
{
    const int64_t end = NowUs() + us;

    while (NowUs() < end)
    {
    }
}

static void Short(void)
{
    if (Runs <= Wanted)
    {
        Start[Runs] = NowUs();
        Runs++;
    }
}

static int Compare(const void *a, const void *b)
{
    const int64_t x = *(const int64_t *)a;
    const int64_t y = *(const int64_t *)b;

    return (x > y) - (x < y);
}

static void Report(const char *name)
{
    static int64_t gap[MAX_RUNS];
    int64_t worst = 0;

    for (int i = 0; i < Wanted; i++)
    {
        const int64_t late = Start[i + 1] - Start[0] - ((int64_t)(i + 1) * PERIOD_US);

        gap[i] = Start[i + 1] - Start[i];
        worst = (late > worst) ? late : worst;
    }
    qsort(gap, (size_t)Wanted, sizeof(gap[0]), Compare);
    (void)printf(
        "%s 回数=%d 間隔us 最小=%lld 中央=%lld 99%%=%lld 最大=%lld 予定からの遅れus 最大=%lld 最後=%lld\n",
        name, Wanted, (long long)gap[0], (long long)gap[Wanted / 2], (long long)gap[(Wanted * 99) / 100],
        (long long)gap[Wanted - 1], (long long)worst,
        (long long)(Start[Wanted] - Start[0] - ((int64_t)Wanted * PERIOD_US)));
    (void)fflush(stdout);
}

#ifdef OS_FREERTOS
static SemaphoreHandle_t Mutex;
static TaskHandle_t Main;
static bool WithLong;
static bool WithMutex;

static void ShortTask(void *unused)
{
    TickType_t wake = xTaskGetTickCount();

    (void)unused;
    while (Runs <= Wanted)
    {
        Short();
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(PERIOD_US / 1000));
    }
    (void)xTaskNotifyGive(Main);
    vTaskSuspend(NULL);
}

static void LongTask(void *unused)
{
    TickType_t wake = xTaskGetTickCount();

    (void)unused;
    while (WithLong)
    {
        Work(LONG_US);
        vTaskDelayUntil(&wake, pdMS_TO_TICKS((LONG_EVERY * PERIOD_US) / 1000));
    }
    vTaskSuspend(NULL);
}

static void SlowAdd(void *unused)
{
    (void)unused;
    for (int i = 0; i < ADDITIONS; i++)
    {
        int value;

        if (WithMutex)
        {
            (void)xSemaphoreTake(Mutex, portMAX_DELAY);
        }
        value = Shared;
        Work(3000);
        Shared = value + 1;
        if (WithMutex)
        {
            (void)xSemaphoreGive(Mutex);
        }
        vTaskDelay(1);
    }
    (void)xTaskNotifyGive(Main);
    vTaskSuspend(NULL);
}

static void FastAdd(void *unused)
{
    (void)unused;
    for (int i = 0; i < ADDITIONS; i++)
    {
        if (WithMutex)
        {
            (void)xSemaphoreTake(Mutex, portMAX_DELAY);
        }
        Shared = Shared + 1;
        if (WithMutex)
        {
            (void)xSemaphoreGive(Mutex);
        }
        vTaskDelay(2);
    }
    (void)xTaskNotifyGive(Main);
    vTaskSuspend(NULL);
}

static TaskHandle_t Create(TaskFunction_t run, UBaseType_t priority)
{
    enum
    {
        WORDS = 16384,
        TASKS = 8
    };
    static StackType_t stack[TASKS][WORDS];
    static StaticTask_t memory[TASKS];
    static int used = 0;
    const int slot = used;

    used++;
    configASSERT(slot < TASKS);
    return xTaskCreateStatic(run, "task", WORDS, NULL, priority, stack[slot], &memory[slot]);
}

static void MeasurePeriod(const char *name, bool withLong)
{
    Runs = 0;
    WithLong = withLong;
    if (withLong)
    {
        (void)Create(LongTask, 1);
    }
    (void)Create(ShortTask, 2);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
    WithLong = false;
    Report(name);
}

static void MeasureSharing(const char *name, bool withMutex)
{
    Shared = 0;
    WithMutex = withMutex;
    (void)Create(SlowAdd, 1);
    (void)Create(FastAdd, 2);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY);
    (void)printf("%s 期待=%d 結果=%d\n", name, 2 * ADDITIONS, Shared);
    (void)fflush(stdout);
}

static void MainTask(void *unused)
{
    (void)unused;
    MeasurePeriod("周期", false);
    MeasurePeriod("優先度", true);
    vTaskDelay(pdMS_TO_TICKS(300)); /* 遅い処理が止まるまで */
    MeasureSharing("排他なし", false);
    MeasureSharing("排他あり", true);
    vTaskEndScheduler();
}

static void RunAll(void)
{
    static StaticSemaphore_t memory;

    Mutex = xSemaphoreCreateMutexStatic(&memory);
    Main = Create(MainTask, 3);
    vTaskStartScheduler();
}
#else
/* 自作の版：EcuM と同じく「前の締め切り＋周期」で起き、処理を順に呼ぶ */
static void MeasurePeriod(const char *name, bool withLong)
{
    int64_t deadline = NowUs();

    Runs = 0;
    for (int tick = 0; Runs <= Wanted; tick++)
    {
        const int64_t wait = deadline - NowUs();

        if (wait > 0)
        {
            const struct timespec rest = {.tv_sec = 0, .tv_nsec = (long)wait * 1000L};
            (void)nanosleep(&rest, NULL);
        }
        Short();
        if (withLong && ((tick % LONG_EVERY) == 0))
        {
            Work(LONG_US);
        }
        deadline += PERIOD_US;
    }
    Report(name);
}

static void RunAll(void)
{
    MeasurePeriod("周期", false);
    MeasurePeriod("優先度", true);
    Shared = 0;
    for (int i = 0; i < ADDITIONS; i++)
    {
        const int value = Shared;

        Work(3000);
        Shared = value + 1;
        Shared = Shared + 1; /* 速い処理は、遅い処理が終わってから動く */
    }
    (void)printf("排他なし 期待=%d 結果=%d\n", 2 * ADDITIONS, Shared);
}
#endif

int main(int argc, char *argv[])
{
    Wanted = (argc > 1) ? atoi(argv[1]) : 1000;
    if ((Wanted < 1) || (Wanted > MAX_RUNS))
    {
        (void)fprintf(stderr, "回数は 1〜%d\n", MAX_RUNS);
        return 2;
    }
    RunAll();
    return 0;
}

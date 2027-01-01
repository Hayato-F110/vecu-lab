/* FreeRTOS の版：処理ごとにタスクを作り、OS が切り替える */
#include "compare.h"

#include <stdlib.h>

#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

/* 優先度。大きいほうが先に動く */
#define SLOW_PRIORITY (1U)
#define FAST_PRIORITY (2U)
#define MAIN_PRIORITY (3U)
#define STACK_WORDS (16384U)
#define TASKS (8U)
/* FreeRTOS の時計の刻みは 1 ms（bsw/os_freertos/FreeRTOSConfig.h の configTICK_RATE_HZ） */
#define PERIOD_TICKS (10U)
#define LONG_TICKS (200U)
#define STOP_TICKS (300U) /* 遅い処理が止まるまで */
#define SLOW_REST (1U)
#define FAST_REST (2U)
#define NEEDED_RATE (1000U) /* 1秒の刻みの数。違えば、上の時間の数を直す */
#define TASK_NAME ("task")
#define NAME_PERIOD ("周期")
#define NAME_PRIORITY ("優先度")
#define NAME_UNGUARDED ("排他なし")
#define NAME_GUARDED ("排他あり")

static void ShortTask(void *unused);
static void LongTask(void *unused);
static void Enter(void);
static void Leave(void);
static void SlowAdd(void *unused);
static void FastAdd(void *unused);
static uint32_t NextStack(void);
static void MeasurePeriod(uint8_t withLong);
static void MeasureSharing(uint8_t withMutex);
static void MainTask(void *unused);

static StackType_t Stacks[TASKS][STACK_WORDS];
static StaticTask_t TaskMemory[TASKS];
static uint32_t StackCount;
static SemaphoreHandle_t Mutex;
static StaticSemaphore_t MutexMemory;
static TickType_t ShortWake; /* 2つの処理の、前に起きる予定だった時刻 */
static TickType_t LongWake;
static TaskHandle_t Main;
static volatile uint32_t Shared;
static volatile uint8_t UsesLong;
static volatile uint8_t UsesMutex;

static void ShortTask(void *unused)
{
    uint8_t done;

    (void)unused;
    ShortWake = xTaskGetTickCount();
    for (;;)
    {
        done = Compare_IsDone();
        if (done == FALSE)
        {
            Compare_Short();
            vTaskDelayUntil(&ShortWake, PERIOD_TICKS);
        }
        else
        {
            (void)xTaskNotifyGive(Main); /* いつも成功を返す */
            vTaskSuspend(NULL);
        }
    }
}

static void LongTask(void *unused)
{
    (void)unused;
    LongWake = xTaskGetTickCount();
    for (;;)
    {
        if (UsesLong == TRUE)
        {
            Compare_Work(LONG_US);
            vTaskDelayUntil(&LongWake, LONG_TICKS);
        }
        else
        {
            vTaskSuspend(NULL);
        }
    }
}

static void Enter(void)
{
    if (UsesMutex == TRUE)
    {
        (void)xSemaphoreTake(Mutex, portMAX_DELAY); /* 取れるまで待つ */
    }
    else
    {
        /* 排他しないと、どうなるかを見る */
    }
}

static void Leave(void)
{
    if (UsesMutex == TRUE)
    {
        (void)xSemaphoreGive(Mutex); /* 自分が取ったものを返す */
    }
    else
    {
        /* 同じく */
    }
}

static void SlowAdd(void *unused)
{
    uint32_t i;
    uint32_t value;

    (void)unused;
    for (i = 0U; i < ADDITIONS; i++)
    {
        Enter();
        value = Shared;
        Compare_Work(SLOW_ADD_US);
        Shared = value + 1U;
        Leave();
        vTaskDelay(SLOW_REST);
    }
    (void)xTaskNotifyGive(Main); /* いつも成功を返す */
    vTaskSuspend(NULL);
}

static void FastAdd(void *unused)
{
    uint32_t i;

    (void)unused;
    for (i = 0U; i < ADDITIONS; i++)
    {
        Enter();
        Shared = Shared + 1U;
        Leave();
        vTaskDelay(FAST_REST);
    }
    (void)xTaskNotifyGive(Main); /* いつも成功を返す */
    vTaskSuspend(NULL);
}

/* 使っていないスタックの番号。タスクは消さないので、使い回さない */
static uint32_t NextStack(void)
{
    uint32_t slot;

    slot = StackCount;
    if (slot >= TASKS)
    {
        abort(); /* 置き場が足りない */
    }
    else
    {
        /* 残りがある */
    }
    StackCount = slot + 1U;
    return slot;
}

static void MeasurePeriod(uint8_t withLong)
{
    uint32_t slot;

    Compare_StartShort();
    UsesLong = withLong;
    if (withLong == TRUE)
    {
        slot = NextStack();
        /* 置き場を渡しているので、必ず作れる */
        (void)xTaskCreateStatic(&LongTask, TASK_NAME, STACK_WORDS, NULL, SLOW_PRIORITY, Stacks[slot],
                                &TaskMemory[slot]);
    }
    else
    {
        /* 10 ms の処理だけ */
    }
    slot = NextStack();
    /* 置き場を渡しているので、必ず作れる */
    (void)xTaskCreateStatic(&ShortTask, TASK_NAME, STACK_WORDS, NULL, FAST_PRIORITY, Stacks[slot],
                            &TaskMemory[slot]);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY); /* 合図が来るまで待つ */
    UsesLong = FALSE;
}

static void MeasureSharing(uint8_t withMutex)
{
    uint32_t slot;

    Shared = 0U;
    UsesMutex = withMutex;
    slot = NextStack();
    /* 置き場を渡しているので、必ず作れる */
    (void)xTaskCreateStatic(&SlowAdd, TASK_NAME, STACK_WORDS, NULL, SLOW_PRIORITY, Stacks[slot],
                            &TaskMemory[slot]);
    slot = NextStack();
    /* 置き場を渡しているので、必ず作れる */
    (void)xTaskCreateStatic(&FastAdd, TASK_NAME, STACK_WORDS, NULL, FAST_PRIORITY, Stacks[slot],
                            &TaskMemory[slot]);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY); /* 合図が来るまで待つ */
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY); /* 合図が来るまで待つ */
}

static void MainTask(void *unused)
{
    uint32_t sum;

    (void)unused;
    MeasurePeriod(FALSE);
    Compare_Report(NAME_PERIOD);
    MeasurePeriod(TRUE);
    Compare_Report(NAME_PRIORITY);
    vTaskDelay(STOP_TICKS);
    MeasureSharing(FALSE);
    sum = Shared;
    Compare_ReportSum(NAME_UNGUARDED, sum);
    MeasureSharing(TRUE);
    sum = Shared;
    Compare_ReportSum(NAME_GUARDED, sum);
    vTaskEndScheduler();
}

void Compare_RunAll(void)
{
    uint32_t slot;
    uint32_t rate;

    rate = configTICK_RATE_HZ;
    if (rate != NEEDED_RATE)
    {
        abort(); /* 時間の長さが違うまま測らない */
    }
    else
    {
        /* 1 ms の刻み */
    }
    Mutex = xSemaphoreCreateMutexStatic(&MutexMemory);
    slot = NextStack();
    Main = xTaskCreateStatic(&MainTask, TASK_NAME, STACK_WORDS, NULL, MAIN_PRIORITY, Stacks[slot],
                             &TaskMemory[slot]);
    vTaskStartScheduler();
}

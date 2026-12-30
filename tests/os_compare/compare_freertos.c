/* FreeRTOS の版：処理ごとにタスクを作り、OS が切り替える */
#include "compare.h"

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

_Static_assert(configTICK_RATE_HZ == 1000, "時計の刻みが 1 ms でなければ、上の数を直す");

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
static TaskHandle_t Main;
static volatile uint32_t Shared;
static volatile uint8_t UsesLong;
static volatile uint8_t UsesMutex;

static void ShortTask(void *unused)
{
    static TickType_t wake;
    uint8_t done;

    (void)unused;
    wake = xTaskGetTickCount();
    for (;;)
    {
        done = Compare_IsDone();
        if (done == FALSE)
        {
            Compare_Short();
            vTaskDelayUntil(&wake, PERIOD_TICKS);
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
    static TickType_t wake;

    (void)unused;
    wake = xTaskGetTickCount();
    for (;;)
    {
        if (UsesLong == TRUE)
        {
            Compare_Work(LONG_US);
            vTaskDelayUntil(&wake, LONG_TICKS);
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
    configASSERT(slot < TASKS);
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
        (void)xTaskCreateStatic(LongTask, "task", STACK_WORDS, NULL, SLOW_PRIORITY, Stacks[slot],
                                &TaskMemory[slot]);
    }
    else
    {
        /* 10 ms の処理だけ */
    }
    slot = NextStack();
    /* 置き場を渡しているので、必ず作れる */
    (void)xTaskCreateStatic(ShortTask, "task", STACK_WORDS, NULL, FAST_PRIORITY, Stacks[slot],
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
    (void)xTaskCreateStatic(SlowAdd, "task", STACK_WORDS, NULL, SLOW_PRIORITY, Stacks[slot],
                            &TaskMemory[slot]);
    slot = NextStack();
    /* 置き場を渡しているので、必ず作れる */
    (void)xTaskCreateStatic(FastAdd, "task", STACK_WORDS, NULL, FAST_PRIORITY, Stacks[slot],
                            &TaskMemory[slot]);
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY); /* 合図が来るまで待つ */
    (void)ulTaskNotifyTake(pdFALSE, portMAX_DELAY); /* 合図が来るまで待つ */
}

static void MainTask(void *unused)
{
    uint32_t sum;

    (void)unused;
    MeasurePeriod(FALSE);
    Compare_Report("周期");
    MeasurePeriod(TRUE);
    Compare_Report("優先度");
    vTaskDelay(STOP_TICKS);
    MeasureSharing(FALSE);
    sum = Shared;
    Compare_ReportSum("排他なし", sum);
    MeasureSharing(TRUE);
    sum = Shared;
    Compare_ReportSum("排他あり", sum);
    vTaskEndScheduler();
}

void Compare_RunAll(void)
{
    static StaticSemaphore_t memory;
    uint32_t slot;

    Mutex = xSemaphoreCreateMutexStatic(&memory);
    slot = NextStack();
    Main = xTaskCreateStatic(MainTask, "task", STACK_WORDS, NULL, MAIN_PRIORITY, Stacks[slot],
                             &TaskMemory[slot]);
    vTaskStartScheduler();
}

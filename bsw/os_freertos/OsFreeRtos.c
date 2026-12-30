/* FreeRTOS の版：Runnable ごとに1つ、本体（受信と時計）に1つのタスクを作る。
 * 本体は Runnable の終わりを待つので、動く順番は自作の版と同じになる。
 * FreeRTOS の時計は使わない（時計は EcuM が進める）。 */
#include "Os_Port.h"

#include <signal.h> /* cppcheck-suppress misra-c2012-21.5 ; DEV-005 */
#include <stddef.h>

#include "FreeRTOS.h"
#include "task.h"

#include "Bsw_Cfg.h"
#include "Os.h"

#define STACK_WORDS (16384U)
#define BODY_PRIORITY (1U)
#define RUNNABLE_PRIORITY (2U)

static TaskHandle_t BodyTask;
static TaskHandle_t Tasks[OS_MAX_TASKS];
static void (*RegisteredBody)(void);
static bool BodyDone;

static void RunnableLoop(void *parameter);
static bool ContinueInterruptedCalls(void);
static bool CreateTasks(void);
static void RunBody(void *parameter);

/* 終わらない（DEV-008） */
/* cppcheck-suppress constParameterCallback ; DEV-007：引数の型は FreeRTOS が決めている */
static void RunnableLoop(void *parameter)
{
    for (;;)
    {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY); /* 期限なしで待つ。戻るのは、合図が来たときだけ */
        if (parameter != NULL)
        {
            /* cppcheck-suppress misra-c2012-11.5 ; DEV-004 */
            Os_Tasks[*(const uint8_t *)parameter].entry();
        }
        else
        {
            /* 起きない。Os_Start が、いつも番号を渡す */
        }
        (void)xTaskNotifyGive(BodyTask); /* いつも成功する（FreeRTOS の仕様） */
    }
}

void Os_RunTask(uint8_t index)
{
    (void)xTaskNotifyGive(Tasks[index]);           /* いつも成功する */
    (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY); /* 期限なしで待つ */
}

/* FreeRTOS の Linux 版は、時計の合図（1 ms ごとのシグナル）で読み書きを中断する。そのままだと、
 * 出来事の書き出しやカウンターの保存が、途中で失敗しうる。中断した読み書きを続ける設定を足す */
static bool ContinueInterruptedCalls(void)
{
    static struct sigaction action;
    uint32_t flags;
    int error;
    bool done;

    flags = (uint32_t)SA_RESTART;
    error = sigaction(SIGALRM, NULL, &action);
    if (error == 0)
    {
        flags |= (uint32_t)action.sa_flags;
        action.sa_flags = (int)flags;
        error = sigaction(SIGALRM, &action, NULL);
    }
    else
    {
        /* 今の設定を読めない。呼ぶ側が、本体を動かさずに終える */
    }
    done = (error == 0);
    return done;
}

static void RunBody(void *parameter)
{
    bool ready;

    (void)parameter;
    ready = ContinueInterruptedCalls();
    if (ready == true)
    {
        RegisteredBody();
        BodyDone = true;
    }
    else
    {
        /* 本体を動かさない。BodyDone が false のままなので、Os_Start が失敗を返す */
    }
    vTaskEndScheduler();
}

Std_ReturnType Os_Start(void (*body)(void))
{
    Std_ReturnType result;
    bool ready;

    result = E_NOT_OK;
    ready = (body != NULL) && (Bsw_Ecu.taskCount <= OS_MAX_TASKS);
    RegisteredBody = body;
    if (ready == true)
    {
        ready = CreateTasks();
    }
    else
    {
        /* 動かすものがないか、タスクが多すぎる */
    }
    if (ready == true)
    {
        vTaskStartScheduler(); /* 本体が終わるまで戻らない */
    }
    else
    {
        /* タスクが多すぎるか、作れない。OS を始めずに失敗を返す */
    }
    if (BodyDone == true)
    {
        result = E_OK;
    }
    else
    {
        /* 本体を動かせなかった */
    }
    return result;
}

/* Runnable ごとに1つと、本体のタスクを作る。1つでも作れなければ false */
static bool CreateTasks(void)
{
    static StaticTask_t memory[OS_MAX_TASKS];
    static StackType_t stack[OS_MAX_TASKS][STACK_WORDS];
    static uint8_t numbers[OS_MAX_TASKS];
    static StaticTask_t bodyMemory;
    static StackType_t bodyStack[STACK_WORDS];
    uint8_t i;
    bool ready;

    ready = true;
    for (i = 0U; i < Bsw_Ecu.taskCount; i++)
    {
        numbers[i] = i;
        Tasks[i] = xTaskCreateStatic(&RunnableLoop, "runnable", STACK_WORDS, &numbers[i], RUNNABLE_PRIORITY,
                                     stack[i], &memory[i]);
        ready = ready && (Tasks[i] != NULL);
    }
    BodyTask = xTaskCreateStatic(&RunBody, "body", STACK_WORDS, NULL, BODY_PRIORITY, bodyStack, &bodyMemory);
    ready = ready && (BodyTask != NULL);
    return ready;
}

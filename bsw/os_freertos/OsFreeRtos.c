/* FreeRTOS の版：Runnable ごとに1つ、本体（受信と時計）に1つのタスクを作る。
 * 本体は Runnable の終わりを待つので、動く順番は自作の版と同じになる。
 * FreeRTOS の時計は使わない（時計は EcuM が進める）。 */
#include <signal.h> /* cppcheck-suppress misra-c2012-21.5 ; DEV-005 */

#include "FreeRTOS.h"
#include "Os_Port.h"
#include "task.h"

#define STACK_WORDS (16384U)
#define BODY_PRIORITY (1U)
#define RUNNABLE_PRIORITY (2U)

static TaskHandle_t BodyTask;
static TaskHandle_t Tasks[OS_MAX_TASKS];
static void (*Body)(void);
static bool BodyDone;

static void RunnableLoop(void *parameter);
static bool ContinueInterruptedCalls(void);
static void RunBody(void *parameter);

/* cppcheck-suppress constParameterCallback ; 引数の型は FreeRTOS が決めている */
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
    bool done;

    done = sigaction(SIGALRM, NULL, &action) == 0;
    if (done)
    {
        action.sa_flags |= SA_RESTART;
        done = sigaction(SIGALRM, &action, NULL) == 0;
    }
    else
    {
        /* 今の設定を読めない。呼ぶ側が、本体を動かさずに終える */
    }
    return done;
}

static void RunBody(void *parameter)
{
    (void)parameter;
    if (ContinueInterruptedCalls())
    {
        Body();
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
    uint8_t i;
    static StaticTask_t bodyMemory;
    static StackType_t bodyStack[STACK_WORDS];
    static StaticTask_t taskMemory[OS_MAX_TASKS];
    static StackType_t taskStack[OS_MAX_TASKS][STACK_WORDS];
    static uint8_t taskNumbers[OS_MAX_TASKS];
    bool ready;

    ready = (body != NULL) && (Bsw_Ecu.taskCount <= OS_MAX_TASKS);
    Body = body;
    for (i = 0U; (i < Bsw_Ecu.taskCount) && ready; i++)
    {
        taskNumbers[i] = i;
        Tasks[i] = xTaskCreateStatic(RunnableLoop, "runnable", STACK_WORDS, &taskNumbers[i],
                                     RUNNABLE_PRIORITY, taskStack[i], &taskMemory[i]);
        ready = Tasks[i] != NULL;
    }
    if (ready)
    {
        BodyTask =
            xTaskCreateStatic(RunBody, "body", STACK_WORDS, NULL, BODY_PRIORITY, bodyStack, &bodyMemory);
        if (BodyTask != NULL)
        {
            vTaskStartScheduler(); /* 本体が終わるまで戻らない */
        }
        else
        {
            /* 本体のタスクを作れない。OS を始めずに失敗を返す */
        }
    }
    else
    {
        /* タスクが多すぎるか、作れない。OS を始めずに失敗を返す */
    }
    return BodyDone ? E_OK : E_NOT_OK;
}

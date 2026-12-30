/* 裏の処理を待たせる差し替え（リンカーの --wrap）。nvm_bench.h の Bench_Hold から Bench_WakeLate までの中身
 */
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "nvm_bench.h"
#include "nvm_calls.h"
#include "unity.h"

#define WAIT_US (100U)
#define MAX_WAITS (100000U) /* 10 秒。ここまで待っても変わらなければ、待つのをやめてテストを落とす */
#define VALUE_SIZE (8U)

_Static_assert(VALUE_SIZE == (sizeof(uint64_t)), "VALUE_SIZE の値");

int __real_sem_wait(sem_t *semaphore);
int __wrap_sem_wait(sem_t *semaphore);
int __real_pthread_join(pthread_t thread, void **result);
int __wrap_pthread_join(pthread_t thread, void **result);

static void WaitWhileHeld(uint64_t value);

static atomic_ullong HeldValue;
static atomic_uchar HoldRequested;
static atomic_uchar LateWake;

void Waits_Reset(void)
{
    atomic_store(&HoldRequested, FALSE);
    atomic_store(&LateWake, FALSE);
}

void Bench_Hold(uint64_t value)
{
    atomic_store(&HeldValue, value);
    atomic_store(&HoldRequested, TRUE);
}

void Bench_Release(void)
{
    atomic_store(&HoldRequested, FALSE);
}

void Bench_WakeLate(void)
{
    atomic_store(&LateWake, TRUE);
}

/* 止めておく値なら、Bench_Release まで待つ */
static void WaitWhileHeld(uint64_t value)
{
    uint32_t i;
    uint64_t held;
    uint8_t holding;

    holding = TRUE;
    for (i = 0U; i < MAX_WAITS; i++)
    {
        held = atomic_load(&HeldValue);
        holding = atomic_load(&HoldRequested);
        if ((holding == TRUE) && (held == value))
        {
            holding = TRUE;
        }
        else
        {
            holding = FALSE;
        }
        if (holding == TRUE)
        {
            (void)usleep(WAIT_US); /* 早く起きても、待つ条件を見直す */
        }
        else
        {
            /* もう待たない */
        }
    }
    if (holding == TRUE)
    {
        abort(); /* Bench_Release を忘れた。スレッドの中なので、Unity では落とせない */
    }
    else
    {
        /* 待たなくてよくなった */
    }
}

/* 書く値が、止めておく値なら待つ */
void Waits_HoldValue(const uint8_t *data, size_t length)
{
    static _Thread_local uint64_t value;

    TEST_ASSERT_NOT_NULL(data);
    value = 0U;
    if (length >= VALUE_SIZE)
    {
        (void)memcpy(&value, data, VALUE_SIZE);
    }
    else
    {
        /* 欄ではない（Bench_FlipBit） */
    }
    WaitWhileHeld(value);
}

int __wrap_sem_wait(sem_t *semaphore)
{
    int result;
    uint32_t i;
    uint8_t late;

    TEST_ASSERT_NOT_NULL(semaphore);
    result = __real_sem_wait(semaphore);
    for (i = 0U; i < MAX_WAITS; i++)
    {
        late = atomic_load(&LateWake);
        if (late == TRUE)
        {
            (void)usleep(WAIT_US); /* 早く起きても、待つ条件を見直す */
        }
        else
        {
            /* もう待たない */
        }
    }
    return result;
}

/* NvM_Stop は、止める合図を出してから、裏の処理の終わりを待つ。ここに来たら、合図はもう出ている */
int __wrap_pthread_join(pthread_t thread, void **result)
{
    int joined;

    TEST_ASSERT_NULL(result); /* NvM_Stop は、終わりの値を受け取らない */
    atomic_store(&LateWake, FALSE);
    joined = __real_pthread_join(thread, result);
    return joined;
}

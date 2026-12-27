/* count.h の中身 */
#include "count.h"

#include <stddef.h>

#include "unity.h"

void Count_Up(uint32_t *number)
{
    uint32_t now;

    TEST_ASSERT_NOT_NULL(number);
    now = *number;
    if (now < UINT32_MAX)
    {
        *number = now + 1U;
    }
    else
    {
        TEST_FAIL_MESSAGE("数が上限を超える");
    }
}

uint64_t Count_Take(uint64_t *next)
{
    uint64_t taken;

    TEST_ASSERT_NOT_NULL(next);
    taken = *next;
    if (taken < UINT64_MAX)
    {
        *next = taken + 1U;
    }
    else
    {
        TEST_FAIL_MESSAGE("カウンターが上限を超える");
    }
    return taken;
}

void Count_Advance(uint32_t *tick, uint32_t ticks)
{
    uint32_t now;

    TEST_ASSERT_NOT_NULL(tick);
    now = *tick;
    *tick = now + ticks; /* 一周してよい */
}

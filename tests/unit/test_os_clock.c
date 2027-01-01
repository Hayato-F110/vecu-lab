/* FreeRTOS の時計が64ビットか。32ビットだと、1 ms ごとに数えて約49日で0に戻る。
 * Linux 版では、設定（configTICK_TYPE_WIDTH_IN_BITS）によらず、FreeRTOS の portmacro.h が幅を決める。
 * FreeRTOS の版を上げて変わったら、ここで気づく */
#include <stddef.h>

#include "FreeRTOS.h"
#include "unity.h"

#define CLOCK_BYTES (8U)

static void clock_is_64_bits(void);

void setUp(void)
{
}

void tearDown(void)
{
}

static void clock_is_64_bits(void)
{
    size_t size;

    size = sizeof(TickType_t);
    TEST_ASSERT_EQUAL_size_t(CLOCK_BYTES, size);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(clock_is_64_bits);
    failed = UNITY_END();
    return failed;
}

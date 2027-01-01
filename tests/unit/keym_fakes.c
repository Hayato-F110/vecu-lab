/* 鍵の更新の単体テスト（test_keym.c）の、いつも同じ答えを返す代役 */
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "unity.h"

uint32_t Os_GetTick(void)
{
    uint32_t tick;

    tick = 0U;
    return tick;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    Std_ReturnType result;

    (void)blockId;
    TEST_ASSERT_NOT_NULL(value);
    *value = 0U;
    result = E_NO_DATA;
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    Std_ReturnType result;

    (void)blockId;
    (void)value;
    result = E_OK;
    return result;
}

/* 入力のバイト列を、頭から順に読む。足りなければ 0 */
#include "fuzz.h"

/* 起こす失敗の種類の境目。208 より小さければ、何も起こさない */
#define FAIL_COUNTER_FROM (208U)
#define FAIL_KEY_FROM (220U)
#define FAIL_RANDOM_FROM (232U)
#define FAIL_TX_FROM (244U)

static const uint8_t *Input;
static Flow Now;

const Flow *Fuzz_GetFlow(void)
{
    const Flow *place;

    place = &Now;
    return place;
}

Flow *Fuzz_EditFlow(void)
{
    Flow *place;

    place = &Now;
    return place;
}

void Fuzz_StartInput(const uint8_t *data, size_t size)
{

    if ((data != NULL) || (size == NONE))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    Input = data;
    Now.inputSize = size;
    Now.inputUsed = 0U;
}

uint8_t Fuzz_TakeByte(void)
{
    uint8_t value;

    value = 0U;
    if (Now.inputUsed < Now.inputSize)
    {
        value = *Input;
        Input = &Input[1];
        Now.inputUsed++;
    }
    else
    {
        /* もうない */
    }
    return value;
}

uint8_t Fuzz_TakePick(uint8_t count)
{
    uint8_t value;

    value = Fuzz_TakeByte();
    value = Fuzz_Pick(value, count);
    return value;
}

uint64_t Fuzz_TakeNumber(uint32_t bytes)
{
    uint32_t i;
    uint64_t value;
    uint8_t next;

    value = 0U;
    for (i = 0U; i < bytes; i++)
    {
        next = Fuzz_TakeByte();
        value = (value << BITS_PER_BYTE) | next;
    }
    return value;
}

void Fuzz_ChooseFailure(uint8_t choice)
{
    World *world;

    world = Fuzz_EditWorld();
    if ((choice >= FAIL_COUNTER_FROM) && (choice < FAIL_KEY_FROM))
    {
        world->fail.counter = TRUE;
    }
    else
    {
        world->fail.counter = FALSE;
    }
    if ((choice >= FAIL_KEY_FROM) && (choice < FAIL_RANDOM_FROM))
    {
        world->fail.keySave = TRUE;
    }
    else
    {
        world->fail.keySave = FALSE;
    }
    if ((choice >= FAIL_RANDOM_FROM) && (choice < FAIL_TX_FROM))
    {
        world->fail.random = TRUE;
    }
    else
    {
        world->fail.random = FALSE;
    }
    if (choice >= FAIL_TX_FROM)
    {
        world->fail.tx = TRUE;
    }
    else
    {
        world->fail.tx = FALSE;
    }
}

uint8_t Fuzz_IsRunning(void)
{
    uint8_t abandoned;
    uint8_t running;

    abandoned = Fuzz_IsAbandoned();
    if ((Now.opsUsed < MAX_OPS) && (Now.inputUsed < Now.inputSize) && (abandoned == FALSE))
    {
        running = TRUE;
    }
    else
    {
        running = FALSE;
    }
    return running;
}

void Fuzz_UseOperation(void)
{
    if (Now.opsUsed < MAX_OPS)
    {
        Now.opsUsed++;
    }
    else
    {
        /* もうない */
    }
}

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
    return &Now;
}

Flow *Fuzz_EditFlow(void)
{
    return &Now;
}

void Fuzz_StartInput(const uint8_t *data, size_t size)
{
    bool given;

    given = (data != NULL) || (size == 0U);
    Fuzz_Require(given);
    Input = data;
    Now.inputLeft = size;
}

uint8_t Fuzz_TakeByte(void)
{
    uint8_t value;

    value = 0U;
    if (Now.inputLeft > 0U)
    {
        value = *Input;
        Input = &Input[1];
        Now.inputLeft -= 1U;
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
    world->fail.counter = (choice >= FAIL_COUNTER_FROM) && (choice < FAIL_KEY_FROM);
    world->fail.keySave = (choice >= FAIL_KEY_FROM) && (choice < FAIL_RANDOM_FROM);
    world->fail.random = (choice >= FAIL_RANDOM_FROM) && (choice < FAIL_TX_FROM);
    world->fail.tx = (choice >= FAIL_TX_FROM);
}

bool Fuzz_IsRunning(void)
{
    bool abandoned;
    bool running;

    abandoned = Fuzz_IsAbandoned();
    running = (Now.opsLeft > 0U) && (Now.inputLeft > 0U) && (abandoned == false);
    return running;
}

void Fuzz_UseOperation(void)
{
    if (Now.opsLeft > 0U)
    {
        Now.opsLeft -= 1U;
    }
    else
    {
        /* もうない */
    }
}

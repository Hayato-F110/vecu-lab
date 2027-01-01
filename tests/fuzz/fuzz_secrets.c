/* 代役：不揮発メモリーの中の鍵と、乱数 */
#include <string.h>

#include "Challenge.h"
#include "Crypto.h"
#include "fuzz.h"

static const uint8_t *StoredKey(uint8_t keyId);

/* 保存してある鍵。なければ NULL */
static const uint8_t *StoredKey(uint8_t keyId)
{
    const FuzzSetup *setup;
    const World *world;
    const uint8_t *key;

    setup = Fuzz_GetSetup();
    world = Fuzz_GetWorld();
    key = NULL;
    if (keyId == setup->unlockKeyId)
    {
        key = world->unlockKey;
    }
    else if (keyId == setup->updateKeyId)
    {
        key = setup->updateKey;
    }
    else if (keyId == setup->speedKeyId)
    {
        key = setup->speedKey;
    }
    else
    {
        /* 設定にない番号 */
    }
    return key;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result;
    const uint8_t *stored;

    if (key != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    stored = StoredKey(keyId);
    result = E_NOT_OK;
    if (stored != NULL)
    {
        (void)memcpy(key, stored, CSM_KEY_LENGTH);
        result = E_OK;
    }
    else
    {
        /* 設定にない番号 */
    }
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Std_ReturnType result;
    const FuzzSetup *setup;
    World *world;
    Item *item;

    if (key != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    world = Fuzz_EditWorld();
    item = Fuzz_AddActual(ITEM_KEY);
    item->id = keyId;
    item->length = CSM_KEY_LENGTH;
    item->stored = world->stored[setup->updateIndex];
    (void)memcpy(item->data, key, CSM_KEY_LENGTH);
    item->ok = TRUE;
    result = E_OK;
    if (world->fail.keySave == TRUE)
    {
        item->ok = FALSE;
        result = E_NOT_OK;
    }
    else if (keyId == setup->unlockKeyId)
    {
        (void)memcpy(world->unlockKey, key, CSM_KEY_LENGTH);
    }
    else
    {
        /* 別の鍵。頼んだことは、F-6 で見つかる */
    }
    return result;
}

Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length)
{
    Std_ReturnType result;
    World *world;
    uint64_t seed;
    uint8_t works;

    if (output != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    world = Fuzz_EditWorld();
    if ((world->fail.random == FALSE) && (length == CHALLENGE_LENGTH))
    {
        works = TRUE;
    }
    else
    {
        works = FALSE;
    }
    result = E_NOT_OK;
    if (works == TRUE)
    {
        world->randomCalls = Fuzz_Next(world->randomCalls); /* 呼ぶたびに違う値 */
        seed = Fuzz_Seed(KIND_RANDOM, world->randomCalls);
        Fuzz_Derive(output, CHALLENGE_LENGTH, seed);
        result = E_OK;
    }
    else
    {
        /* 乱数を作れない */
    }
    return result;
}

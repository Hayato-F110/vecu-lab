/* 暗号の窓口。鍵の番号を鍵の値に結びつける。鍵の値を上の層に返す関数は作らない（HSM の形だけの真似） */
#include <string.h>

#include "Bsw.h"

typedef struct
{
    uint8_t id;
    uint8_t value[CSM_KEY_LENGTH];
} KeySlot;

static KeySlot Slots[BSW_MAX_MESSAGES];
static uint8_t SlotCount = 0U;

static const uint8_t *FindKey(uint8_t keyId);

static const uint8_t *FindKey(uint8_t keyId)
{
    const uint8_t *found = NULL;

    for (uint8_t i = 0U; i < SlotCount; i++)
    {
        if (Slots[i].id == keyId)
        {
            found = Slots[i].value;
        }
        else
        {
            /* 別の鍵。次を見る */
        }
    }
    return found;
}

Std_ReturnType Csm_Init(void)
{
    Std_ReturnType result = E_OK;

    SlotCount = 0U;
    if (Bsw_Ecu.messageCount > BSW_MAX_MESSAGES)
    {
        result = E_NOT_OK;
    }
    else
    {
        /* 置き場に入る */
    }
    for (uint8_t i = 0U; (i < Bsw_Ecu.messageCount) && (result == E_OK); i++)
    {
        const uint8_t keyId = Bsw_Messages[i].keyId;

        if (FindKey(keyId) == NULL)
        {
            result = NvM_ReadKey(keyId, Slots[SlotCount].value);
            if (result == E_OK)
            {
                Slots[SlotCount].id = keyId;
                SlotCount++;
            }
            else
            {
                /* 鍵を読めない。くり返しを抜けて、失敗を返す */
            }
        }
        else
        {
            /* 読みずみ。いくつかのメッセージが、同じ鍵を使う */
        }
    }
    return result;
}

Std_ReturnType Csm_AeadEncrypt(uint8_t keyId, const Csm_AeadInput *in, const Csm_AeadOutput *out)
{
    const uint8_t *const key = FindKey(keyId);

    return (key == NULL) ? E_NOT_OK : Crypto_Encrypt(key, in, out);
}

Std_ReturnType Csm_AeadDecrypt(uint8_t keyId, const Csm_AeadInput *in, uint8_t *output)
{
    const uint8_t *const key = FindKey(keyId);

    return (key == NULL) ? E_NOT_OK : Crypto_Decrypt(key, in, output);
}

Std_ReturnType Csm_RandomGenerate(uint8_t *output, uint32_t length)
{
    return Crypto_Random(output, length);
}

Std_ReturnType Csm_KeyUpdate(uint8_t keyId, const uint8_t *value)
{
    Std_ReturnType result = E_NOT_OK;

    for (uint8_t i = 0U; i < SlotCount; i++)
    {
        if (Slots[i].id == keyId)
        {
            /* 保存が先、使い始めるのがあと。逆だと、電源を入れ直したときに前の鍵へ戻る */
            result = NvM_WriteKey(keyId, value);
            if (result == E_OK)
            {
                (void)memcpy(Slots[i].value, value, CSM_KEY_LENGTH);
            }
            else
            {
                /* 保存できない。前の鍵のまま動く */
            }
        }
        else
        {
            /* 別の鍵。変えない */
        }
    }
    return result;
}

bool Csm_IsKeyEqual(uint8_t keyId, const uint8_t *value)
{
    const uint8_t *const key = FindKey(keyId);
    uint8_t difference = 0U;

    /* 違いを見つけても途中でやめない。やめると、かかる時間から何バイト目まで合ったかが分かる */
    for (uint32_t i = 0U; (i < CSM_KEY_LENGTH) && (key != NULL); i++)
    {
        difference |= (uint8_t)(key[i] ^ value[i]);
    }
    return (key != NULL) && (difference == 0U);
}

bool Csm_AreKeysEqual(uint8_t firstKeyId, uint8_t secondKeyId)
{
    const uint8_t *const second = FindKey(secondKeyId);

    return (second != NULL) && Csm_IsKeyEqual(firstKeyId, second);
}

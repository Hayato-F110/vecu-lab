/* 暗号の窓口。鍵の番号を鍵の値に結びつける。鍵の値を上の層に返す関数は作らない（HSM の形だけの真似） */
#include "Csm.h"

#include <stddef.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "Crypto.h"
#include "NvM.h"

typedef struct
{
    uint32_t id; /* 鍵の番号。構造体を4の倍数バイトにするため、4バイトで持つ */
    uint8_t value[CSM_KEY_LENGTH];
} KeySlot;

static const uint8_t *FindKey(uint8_t keyId);
static Std_ReturnType LoadKey(uint8_t keyId);

static KeySlot Slots[BSW_MAX_MESSAGES];
static uint8_t SlotCount;

static const uint8_t *FindKey(uint8_t keyId)
{
    uint8_t i;
    const uint8_t *found;

    found = NULL;
    for (i = 0U; i < SlotCount; i++)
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

/* 鍵を1つ読み、置き場に入れる。もう読んであれば、何もしない */
static Std_ReturnType LoadKey(uint8_t keyId)
{
    const uint8_t *known;
    Std_ReturnType result;

    known = FindKey(keyId);
    result = E_OK;
    if (known != NULL)
    {
        /* 読みずみ。いくつかのメッセージが、同じ鍵を使う */
    }
    else if (SlotCount < BSW_MAX_MESSAGES)
    {
        result = NvM_ReadKey(keyId, Slots[SlotCount].value);
        if (result == E_OK)
        {
            Slots[SlotCount].id = keyId;
            SlotCount++;
        }
        else
        {
            /* 鍵を読めない。Csm_Init が、残りを読まずに失敗を返す */
        }
    }
    else
    {
        result = E_NOT_OK; /* 起きない。鍵の数は、メッセージの数を超えない */
    }
    return result;
}

Std_ReturnType Csm_Init(void)
{
    uint8_t i;
    Std_ReturnType result;

    result = E_OK;
    SlotCount = 0U;
    if (Bsw_Ecu.messageCount > BSW_MAX_MESSAGES)
    {
        result = E_NOT_OK;
    }
    else
    {
        /* 置き場に入る */
    }
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (result == E_OK)
        {
            result = LoadKey(Bsw_Messages[i].keyId);
        }
        else
        {
            /* 置き場に入らないか、前の鍵を読めなかった。残りは読まない */
        }
    }
    return result;
}

void Csm_DeInit(void)
{
    uint32_t i;

    /* 使っていない置き場も消す。読み込みに失敗した鍵が、数えないまま残っていても消える */
    for (i = 0U; i < BSW_MAX_MESSAGES; i++)
    {
        Crypto_Wipe(Slots[i].value, CSM_KEY_LENGTH);
    }
    SlotCount = 0U;
}

Std_ReturnType Csm_AeadEncrypt(uint8_t keyId, Csm_AeadInput in, Csm_AeadOutput out)
{
    const uint8_t *key;
    Std_ReturnType result;

    key = FindKey(keyId);
    result = E_NOT_OK;
    if (key != NULL)
    {
        result = Crypto_Encrypt(key, in, out);
    }
    else
    {
        /* 鍵がない。平文のまま送らせない */
    }
    return result;
}

Std_ReturnType Csm_AeadDecrypt(uint8_t keyId, Csm_AeadInput in, uint8_t *output)
{
    const uint8_t *key;
    Std_ReturnType result;

    key = FindKey(keyId);
    result = E_NOT_OK;
    if ((key != NULL) && (output != NULL))
    {
        result = Crypto_Decrypt(key, in, output);
    }
    else
    {
        /* 鍵か、書く所がない。認証に失敗したのと同じ扱いにする */
    }
    return result;
}

Std_ReturnType Csm_RandomGenerate(uint8_t *output, uint32_t length)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if (output != NULL)
    {
        result = Crypto_Random(output, length);
    }
    else
    {
        /* 書く所がない */
    }
    return result;
}

Std_ReturnType Csm_KeyUpdate(uint8_t keyId, const uint8_t *value)
{
    uint8_t i;
    Std_ReturnType result;

    result = E_NOT_OK;
    for (i = 0U; i < SlotCount; i++)
    {
        if ((value != NULL) && (Slots[i].id == keyId))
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
            /* 別の鍵か、値がない。変えない */
        }
    }
    return result;
}

uint8_t Csm_IsKeyEqual(uint8_t keyId, const uint8_t *value)
{
    const uint8_t *key;
    uint8_t difference;
    uint8_t usable;
    uint8_t equal;
    uint32_t i;

    key = FindKey(keyId);
    difference = 0U;
    if ((key != NULL) && (value != NULL))
    {
        usable = TRUE;
        /* 違いを見つけても途中でやめない。やめると、かかる時間から何バイト目まで合ったかが分かる */
        for (i = 0U; i < CSM_KEY_LENGTH; i++)
        {
            difference |= (uint8_t)(key[i] ^ value[i]);
        }
    }
    else
    {
        usable = FALSE;
        /* 比べるものがない */
    }
    if ((usable == TRUE) && (difference == NO_BITS))
    {
        equal = TRUE;
    }
    else
    {
        equal = FALSE;
    }
    return equal;
}

uint8_t Csm_AreKeysEqual(uint8_t firstKeyId, uint8_t secondKeyId)
{
    const uint8_t *second;
    uint8_t equal;

    second = FindKey(secondKeyId);
    equal = FALSE;
    if (second != NULL)
    {
        equal = Csm_IsKeyEqual(firstKeyId, second);
    }
    else
    {
        /* 比べる鍵がない */
    }
    return equal;
}

/* 暗号ドライバー：AES-128-GCM と乱数。wolfSSL を呼ぶのはこのファイルだけ（替えるときは、ここだけを直す） */
#include <wolfssl/options.h>

#include <wolfssl/wolfcrypt/aes.h>
#include <wolfssl/wolfcrypt/random.h>

#include "Bsw.h"

Std_ReturnType Crypto_Encrypt(const uint8_t *key, const Csm_AeadInput *in, uint8_t *output, uint8_t *tag)
{
    Aes aes;
    Std_ReturnType result = E_NOT_OK;

    if (wc_AesInit(&aes, NULL, INVALID_DEVID) == 0)
    {
        if ((wc_AesGcmSetKey(&aes, key, CSM_KEY_LENGTH) == 0) &&
            (wc_AesGcmEncrypt(&aes, output, in->input, in->inputLength, in->nonce, CSM_NONCE_LENGTH, tag,
                              SECPDU_TAG_LENGTH, in->aad, in->aadLength) == 0))
        {
            result = E_OK;
        }
        wc_AesFree(&aes);
    }
    return result;
}

Std_ReturnType Crypto_Decrypt(const uint8_t *key, const Csm_AeadInput *in, const uint8_t *tag,
                              uint8_t *output)
{
    Aes aes;
    Std_ReturnType result = E_NOT_OK;

    if (wc_AesInit(&aes, NULL, INVALID_DEVID) == 0)
    {
        if ((wc_AesGcmSetKey(&aes, key, CSM_KEY_LENGTH) == 0) &&
            (wc_AesGcmDecrypt(&aes, output, in->input, in->inputLength, in->nonce, CSM_NONCE_LENGTH, tag,
                              SECPDU_TAG_LENGTH, in->aad, in->aadLength) == 0))
        {
            result = E_OK;
        }
        wc_AesFree(&aes);
    }
    return result;
}

/* 真性乱数ではない。OS の乱数を種にして、wolfSSL の Hash_DRBG（NIST SP 800-90A）で作る擬似乱数。
 * HSM のある実機では、この関数の中身を HSM の乱数に替える。
 * 呼ぶのはキー操作のたびなので、状態を持ち続けず、毎回 OS から種を取る */
Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length)
{
    WC_RNG rng;
    Std_ReturnType result = E_NOT_OK;

    if (wc_InitRng(&rng) == 0)
    {
        if (wc_RNG_GenerateBlock(&rng, output, length) == 0)
        {
            result = E_OK;
        }
        (void)wc_FreeRng(&rng);
    }
    return result;
}

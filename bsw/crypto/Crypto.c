/* 暗号ドライバー：AES-128-GCM。wolfSSL を呼ぶのはこのファイルだけ（替えるときは、ここだけを直す） */
#include <wolfssl/options.h>

#include <wolfssl/wolfcrypt/aes.h>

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

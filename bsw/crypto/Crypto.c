/* 暗号ドライバー：AES-128-GCM と乱数。wolfSSL を呼ぶのはこのファイルだけ（替えるときは、ここだけを直す） */
#include <string.h>

#include <wolfssl/options.h>

#include <wolfssl/wolfcrypt/aes.h>
#include <wolfssl/wolfcrypt/random.h>

#include "Bsw.h"

static bool Begin(Aes *aes, const uint8_t *key);

/* 鍵を入れて、使える状態にする。true のときだけ、使い終わったら wc_AesFree を呼び、中身を消す */
static bool Begin(Aes *aes, const uint8_t *key)
{
    bool ready;

    ready = false;
    if ((aes != NULL) && (key != NULL) && (wc_AesInit(aes, NULL, INVALID_DEVID) == 0))
    {
        ready = (wc_AesGcmSetKey(aes, key, CSM_KEY_LENGTH) == 0);
        if (!ready)
        {
            wc_AesFree(aes);
            explicit_bzero(aes, sizeof(*aes)); /* 鍵の一部が入っていることがある */
        }
        else
        {
            /* 片付けは、呼ぶ側が使い終わってからする */
        }
    }
    else
    {
        /* 準備できない。片付けるものもない */
    }
    return ready;
}

Std_ReturnType Crypto_Encrypt(const uint8_t *key, Csm_AeadInput in, Csm_AeadOutput out)
{
    static Aes aes; /* 鍵から作った値が入る。使い終わったら、すぐ消す */
    Std_ReturnType result;

    result = E_NOT_OK;
    if ((key != NULL) && Begin(&aes, key))
    {
        int error;

        error = wc_AesGcmEncrypt(&aes, out.data, in.input, in.inputLength, in.nonce, CSM_NONCE_LENGTH,
                                 out.tag, SECPDU_TAG_LENGTH, in.aad, in.aadLength);
        result = (error == 0) ? E_OK : E_NOT_OK;
        wc_AesFree(&aes);
        explicit_bzero(&aes, sizeof(aes));
    }
    else
    {
        /* 暗号化せずに失敗を返す。平文のまま送らせない */
    }
    return result;
}

Std_ReturnType Crypto_Decrypt(const uint8_t *key, Csm_AeadInput in, uint8_t *output)
{
    static Aes aes; /* 鍵から作った値が入る。使い終わったら、すぐ消す */
    Std_ReturnType result;

    result = E_NOT_OK;
    if ((key != NULL) && (output != NULL) && Begin(&aes, key))
    {
        /* 認証タグが合わなければ、wolfSSL が 0 以外を返す */
        int error;

        error = wc_AesGcmDecrypt(&aes, output, in.input, in.inputLength, in.nonce, CSM_NONCE_LENGTH, in.tag,
                                 SECPDU_TAG_LENGTH, in.aad, in.aadLength);
        result = (error == 0) ? E_OK : E_NOT_OK;
        wc_AesFree(&aes);
        explicit_bzero(&aes, sizeof(aes));
    }
    else
    {
        /* 確かめられないフレームは、認証に失敗したのと同じ扱いにする */
    }
    return result;
}

/* 真性乱数ではない。OS の乱数を種にして、wolfSSL の Hash_DRBG（NIST SP 800-90A）で作る擬似乱数。
 * HSM のある実機では、この関数の中身を HSM の乱数に替える。
 * 状態を持ち続けず、毎回 OS から種を取る。呼ぶのは開始の合図が届くたびで、周期は設定で決まる。
 * 遅い乱数に替えるときは、この回数に間に合うかを確かめる */
Std_ReturnType Crypto_Random(uint8_t *output, uint32_t length)
{
    static WC_RNG rng;
    Std_ReturnType result;

    result = E_NOT_OK;
    if ((output != NULL) && (wc_InitRng(&rng) == 0))
    {
        if (wc_RNG_GenerateBlock(&rng, output, length) == 0)
        {
            result = E_OK;
        }
        else
        {
            /* 作れない。呼ぶ側は、output を使わない */
        }
        (void)wc_FreeRng(&rng); /* 失敗しても、作った乱数は使える。次は、新しく準備する */
    }
    else
    {
        /* 種を取れない。呼ぶ側は、output を使わない */
    }
    return result;
}

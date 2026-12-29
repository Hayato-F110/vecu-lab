/* 暗号ドライバー：AES-128-GCM と乱数。wolfSSL を呼ぶのはこのファイルだけ（替えるときは、ここだけを直す） */
#include "Crypto.h"

#include <stddef.h>
#include <string.h>

#include <wolfssl/options.h>

#include <wolfssl/wolfcrypt/aes.h>
#include <wolfssl/wolfcrypt/random.h>

#define AES_LENGTH (sizeof(Aes))

static bool Begin(Aes *aes, const uint8_t *key);
static void End(Aes *aes);
static void Clear(uint8_t *output, uint32_t length);

/* 鍵を入れて、使える状態にする。true のときだけ、使い終わったら End を呼び、中身を消す */
static bool Begin(Aes *aes, const uint8_t *key)
{
    int error;
    bool usable;
    bool ready;

    ready = false;
    error = -1;
    usable = (aes != NULL) && (key != NULL);
    if (usable == true)
    {
        error = wc_AesInit(aes, NULL, INVALID_DEVID);
    }
    else
    {
        /* 準備できない。片付けるものもない */
    }
    if (error == 0)
    {
        error = wc_AesGcmSetKey(aes, key, CSM_KEY_LENGTH);
        ready = (error == 0);
        if (ready == false)
        {
            End(aes); /* 鍵の一部が入っていることがある */
        }
        else
        {
            /* 片付けは、呼ぶ側が使い終わってからする */
        }
    }
    else
    {
        /* 同上 */
    }
    return ready;
}

/* 使い終わったら、鍵から作った値を消す */
static void End(Aes *aes)
{
    if (aes != NULL)
    {
        wc_AesFree(aes);
        explicit_bzero(aes, AES_LENGTH);
    }
    else
    {
        /* 消すものがない */
    }
}

/* 失敗した復号の出力を消す。wolfSSL の資料では、失敗した出力の中身は決まっていない */
static void Clear(uint8_t *output, uint32_t length)
{
    if (output != NULL)
    {
        explicit_bzero(output, length);
    }
    else
    {
        /* 消すものがない */
    }
}

Std_ReturnType Crypto_Encrypt(const uint8_t *key, Csm_AeadInput in, Csm_AeadOutput out)
{
    static Aes aes; /* 鍵から作った値が入る。使い終わったら、すぐ消す */
    Std_ReturnType result;
    int error;
    bool ready;

    result = E_NOT_OK;
    error = -1;
    ready = false;
    if (key != NULL)
    {
        ready = Begin(&aes, key);
    }
    else
    {
        /* 鍵がない */
    }
    if (ready == true)
    {
        error = wc_AesGcmEncrypt(&aes, out.data, in.input, in.inputLength, in.nonce, CSM_NONCE_LENGTH,
                                 out.tag, CSM_TAG_LENGTH, in.aad, in.aadLength);
        End(&aes);
    }
    else
    {
        /* 暗号化せずに失敗を返す。平文のまま送らせない */
    }
    if (error == 0)
    {
        result = E_OK;
    }
    else
    {
        /* 暗号化できない */
    }
    return result;
}

Std_ReturnType Crypto_Decrypt(const uint8_t *key, Csm_AeadInput in, uint8_t *output)
{
    static Aes aes; /* 鍵から作った値が入る。使い終わったら、すぐ消す */
    Std_ReturnType result;
    int error;
    bool ready;

    result = E_NOT_OK;
    error = -1;
    ready = (key != NULL) && (output != NULL);
    if (ready == true)
    {
        ready = Begin(&aes, key);
    }
    else
    {
        /* 鍵か、書く所がない */
    }
    if (ready == true)
    {
        /* 認証タグが合わなければ、wolfSSL が 0 以外を返す */
        error = wc_AesGcmDecrypt(&aes, output, in.input, in.inputLength, in.nonce, CSM_NONCE_LENGTH, in.tag,
                                 CSM_TAG_LENGTH, in.aad, in.aadLength);
        End(&aes);
    }
    else
    {
        /* 確かめられないフレームは、認証に失敗したのと同じ扱いにする */
    }
    if (error == 0)
    {
        result = E_OK;
    }
    else
    {
        /* 認証に失敗したか、確かめられない。認証に通っていない平文を残さない */
        Clear(output, in.inputLength);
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
    int error;

    result = E_NOT_OK;
    error = -1;
    if (output != NULL)
    {
        error = wc_InitRng(&rng);
    }
    else
    {
        /* 書く所がない */
    }
    if (error == 0)
    {
        error = wc_RNG_GenerateBlock(&rng, output, length);
        (void)wc_FreeRng(&rng); /* 失敗しても、作った乱数は使える。次は、新しく準備する */
    }
    else
    {
        /* 種を取れない。呼ぶ側は、output を使わない */
    }
    if (error == 0)
    {
        result = E_OK;
    }
    else
    {
        /* 作れない。呼ぶ側は、output を使わない */
    }
    return result;
}

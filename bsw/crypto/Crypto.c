/* 暗号ドライバー：AES-128-GCM と乱数。wolfSSL を呼ぶのはこのファイルだけ（替えるときは、ここだけを直す） */
#include "Crypto.h"

#include <stddef.h>
#include <string.h>

#include <wolfssl/options.h>

#include <wolfssl/wolfcrypt/aes.h>
#include <wolfssl/wolfcrypt/random.h>

#define NO_ERROR (0U) /* wolfSSL の関数の、成功の値 */

static Std_ReturnType ResultOf(uint32_t error);
static Std_ReturnType Begin(const uint8_t *key);
static void End(void);

static const WC_RNG NoRng = {0}; /* 何も入っていない、初めの値 */

static Aes Worker; /* 鍵から作った値が入る。使い終わったら、すぐ消す */

static Std_ReturnType ResultOf(uint32_t error)
{
    Std_ReturnType result;

    if (error == NO_ERROR)
    {
        result = E_OK;
    }
    else
    {
        result = E_NOT_OK;
    }
    return result;
}

/* 鍵を入れて、使える状態にする。E_OK のときだけ、使い終わったら End を呼び、中身を消す */
static Std_ReturnType Begin(const uint8_t *key)
{
    Std_ReturnType result;
    int error;

    result = E_NOT_OK;
    if (key != NULL)
    {
        error = wc_AesInit(&Worker, NULL, INVALID_DEVID);
        result = ResultOf((uint32_t)error);
    }
    else
    {
        /* 鍵がない。片付けるものもない */
    }
    if (result == E_OK)
    {
        error = wc_AesGcmSetKey(&Worker, key, CSM_KEY_LENGTH);
        result = ResultOf((uint32_t)error);
        if (result != E_OK)
        {
            End(); /* 鍵の一部が入っていることがある */
        }
        else
        {
            /* 片付けは、呼ぶ側が使い終わってからする */
        }
    }
    else
    {
        /* 準備できない */
    }
    return result;
}

/* 使い終わったら、鍵から作った値を消す */
static void End(void)
{
    size_t length;

    length = sizeof(Worker);
    wc_AesFree(&Worker);
    explicit_bzero(&Worker, length);
}

/* 最適化で消えない書き方で、0 にする */
void Crypto_Wipe(uint8_t *data, uint32_t length)
{
    if (data != NULL)
    {
        explicit_bzero(data, length);
    }
    else
    {
        /* 消すものがない */
    }
}

Std_ReturnType Crypto_Encrypt(const uint8_t *key, Csm_AeadInput in, Csm_AeadOutput out)
{
    Std_ReturnType result;
    int error;

    result = E_NOT_OK;
    if (key != NULL)
    {
        result = Begin(key);
    }
    else
    {
        /* 鍵がない */
    }
    if (result == E_OK)
    {
        error = wc_AesGcmEncrypt(&Worker, out.data, in.input, in.inputLength, in.nonce, CSM_NONCE_LENGTH,
                                 out.tag, CSM_TAG_LENGTH, in.aad, in.aadLength);
        result = ResultOf((uint32_t)error);
        End();
    }
    else
    {
        /* 暗号化せずに失敗を返す。平文のまま送らせない */
    }
    return result;
}

Std_ReturnType Crypto_Decrypt(const uint8_t *key, Csm_AeadInput in, uint8_t *output)
{
    Std_ReturnType result;
    int error;

    result = E_NOT_OK;
    if ((key != NULL) && (output != NULL))
    {
        result = Begin(key);
    }
    else
    {
        /* 鍵か、書く所がない */
    }
    if (result == E_OK)
    {
        /* 認証タグが合わなければ、wolfSSL が 0 以外を返す */
        error = wc_AesGcmDecrypt(&Worker, output, in.input, in.inputLength, in.nonce, CSM_NONCE_LENGTH,
                                 in.tag, CSM_TAG_LENGTH, in.aad, in.aadLength);
        result = ResultOf((uint32_t)error);
        End();
    }
    else
    {
        /* 確かめられないフレームは、認証に失敗したのと同じ扱いにする */
    }
    if (result != E_OK)
    {
        /* 認証に通っていない平文を残さない。wolfSSL は、失敗した出力の中身を決めていない */
        Crypto_Wipe(output, in.inputLength);
    }
    else
    {
        /* 認証に通った */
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
    if (output != NULL)
    {
        error = wc_InitRng(&rng);
        result = ResultOf((uint32_t)error);
    }
    else
    {
        /* 書く所がない */
    }
    if (result == E_OK)
    {
        error = wc_RNG_GenerateBlock(&rng, output, length);
        result = ResultOf((uint32_t)error); /* 作れなければ、呼ぶ側は output を使わない */
        (void)wc_FreeRng(&rng);             /* 失敗しても、作った乱数は使える。次は、新しく準備する */
    }
    else
    {
        /* 種を取れない。呼ぶ側は、output を使わない */
    }
    rng = NoRng;
    return result;
}

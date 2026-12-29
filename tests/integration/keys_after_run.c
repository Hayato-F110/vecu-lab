/* ECU が終わったあとに、鍵が残っていないかを見る入口。ecu_b の main.c
 * の代わりに使う（test_start_guards.py）。 終わりの番号は、鍵が残っていれば
 * LEFT_KEY。そうでなければ、本物の入口と同じ */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "Bsw_Cfg.h"
#include "Csm.h"
#include "EcuM.h"
#include "Std_Types.h"

#define LEFT_KEY (3)

static bool IsKeyUsable(void);

/* ECU が使う鍵で、暗号化してみる */
static bool IsKeyUsable(void)
{
    static uint8_t nonce[CSM_NONCE_LENGTH];
    static uint8_t data[1];
    static uint8_t tag[CSM_TAG_LENGTH];
    static Csm_AeadInput in;
    static Csm_AeadOutput out;
    Std_ReturnType result;
    bool usable;

    in.nonce = nonce;
    in.aad = nonce;
    in.aadLength = CSM_NONCE_LENGTH;
    in.input = data;
    in.inputLength = 1U;
    out.data = data;
    out.tag = tag;
    result = Csm_AeadEncrypt(Bsw_Messages[0].keyId, in, out);
    usable = (result == E_OK);
    return usable;
}

int main(int argc, char *argv[])
{
    Std_ReturnType result;
    bool usable;
    int code;

    (void)argc; /* argv は NULL で終わるので、数は要らない */
    result = E_NOT_OK;
    if (argv != NULL)
    {
        result = EcuM_Run(argv);
    }
    else
    {
        /* 起きない。引数がなくても、argv はある */
    }
    usable = IsKeyUsable();
    code = EXIT_FAILURE;
    if (usable == true)
    {
        code = LEFT_KEY;
    }
    else if (result == E_OK)
    {
        code = EXIT_SUCCESS;
    }
    else
    {
        /* 起動に失敗した */
    }
    if (usable == false)
    {
        (void)puts("鍵：使えない"); /* 書けなければ、テストが落ちる */
    }
    else
    {
        /* 終わりの番号で知らせる */
    }
    return code;
}

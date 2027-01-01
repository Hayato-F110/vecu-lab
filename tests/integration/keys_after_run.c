/* ECU が終わったあとに、鍵が残っていないかを見る入口（test_start_guards.py）。
 * ecu_b の main.c の代わりに使う。
 * 保存を待っている中身を消す処理（SecPdu_DeInit）が呼ばれたかも、行で知らせる。
 * 終わりの番号は、鍵が残っていれば LEFT_KEY。そうでなければ、本物の入口と同じ */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "Bsw_Cfg.h"
#include "EcuM.h"
#include "Std_Types.h"
#include "csm_use.h"

#define LEFT_KEY (3)
#define TEXT_WIPED ("待っている中身：消す")
#define TEXT_KEY_GONE ("鍵：使えない")
#define FIRST_MESSAGE (0U)

void __wrap_SecPdu_DeInit(void);
void __real_SecPdu_DeInit(void);

/* 呼ばれたことを知らせてから、本物を呼ぶ（リンカーの --wrap で差し替える） */
void __wrap_SecPdu_DeInit(void)
{
    (void)puts(TEXT_WIPED); /* 書けなければ、テストが落ちる */
    __real_SecPdu_DeInit();
}

int main(int argc, char *argv[])
{
    Std_ReturnType result;
    uint8_t usable;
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
    usable = CsmUse_IsUsable(Bsw_Messages[FIRST_MESSAGE].keyId);
    code = EXIT_FAILURE;
    if (usable == TRUE)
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
    if (usable == FALSE)
    {
        (void)puts(TEXT_KEY_GONE); /* 書けなければ、テストが落ちる */
    }
    else
    {
        /* 終わりの番号で知らせる */
    }
    return code;
}

/* 起動のときの、部品の準備。失敗したら、理由を標準エラーに書いて止める */
#include "EcuM_Prepare.h"

#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "EcuM_Output.h"
#include "EcuM_Standard.h"
#include "EcuM_Stored.h"
#include "Rte_Cbk.h"

#define CAN_VARIABLE ("VECU_CAN_IF")
#define DEFAULT_CAN ("vcan0")

/* 標準エラーに書く文。先頭は ECU の名前 */
#define PLAIN_FORMAT ("%s: %s\n")
#define CAN_FORMAT ("%s: CAN の口 %s を開けない\n")
#define NO_STANDARD ("閉じた標準入出力を埋められない")
#define NO_OUTPUT ("標準出力を、待たされない設定にできない")

static uint8_t PrepareStandard(void);
static uint8_t PrepareOutput(void);
static uint8_t PrepareCan(void);
static uint8_t PrepareConsole(void);

/* 起動できない理由を、標準エラーに書く。書けなくても、終了コードで分かる */
void EcuMPrepare_Complain(const char *reason)
{
    if (reason != NULL)
    {
        (void)fprintf(stderr, PLAIN_FORMAT, Bsw_Ecu.name, reason); /* 書けなくても、終了コードで分かる */
    }
    else
    {
        /* 起きない。呼ぶ側は、いつも理由を渡す */
    }
}

static uint8_t PrepareCan(void)
{
    const char *interfaceName;
    Std_ReturnType result;
    uint8_t ready;

    interfaceName = getenv(CAN_VARIABLE); /* cppcheck-suppress misra-c2012-21.8 ; DEV-010 */
    if (interfaceName == NULL)
    {
        interfaceName = DEFAULT_CAN;
    }
    else
    {
        /* 環境変数の示す口を使う */
    }
    result = CanIf_Init(interfaceName);
    if (result == E_OK)
    {
        ready = TRUE;
        /* 開けた */
    }
    else
    {
        ready = FALSE;
        /* 口がないか、CAN FD を使えない */
        (void)fprintf(stderr, CAN_FORMAT, Bsw_Ecu.name, interfaceName); /* 書けなくても、終了コードで分かる */
    }
    return ready;
}

/* 閉じた標準入力・標準出力・標準エラーを埋める。ほかのファイルや CAN の口を開く前に呼ぶ（SWR-045） */
static uint8_t PrepareStandard(void)
{
    uint8_t ready;

    ready = EcuMStandard_Fill();
    if (ready == FALSE)
    {
        EcuMPrepare_Complain(NO_STANDARD); /* 直せるのは PC の側 */
    }
    else
    {
        /* 3つとも開いている */
    }
    return ready;
}

static uint8_t PrepareOutput(void)
{
    Std_ReturnType result;
    uint8_t ready;

    result = EcuMOutput_Init();
    if (result == E_OK)
    {
        ready = TRUE;
        /* 使える */
    }
    else
    {
        ready = FALSE;
        /* このまま動くと、読まれない出力に待たされて、施錠が止まりうる */
        EcuMPrepare_Complain(NO_OUTPUT);
    }
    return ready;
}

/* 標準入力・標準出力・標準エラー。ほかのファイルや CAN の口を開く前に準備する */
static uint8_t PrepareConsole(void)
{
    uint8_t ready;

    ready = PrepareStandard();
    if (ready == TRUE)
    {
        ready = PrepareOutput();
    }
    else
    {
        /* 理由は、失敗した所で出した */
    }
    return ready;
}

/* 基本ソフトを、下の層が使えるようになった順に準備する。1つでも失敗したら、理由を標準エラーに出して FALSE。
 * 標準エラーに書けなくても、終了コードで分かる */
uint8_t EcuMPrepare_All(uint8_t manual)
{
    uint8_t ready;

    BswM_Init();
    Rte_Start();
    ready = PrepareConsole();
    if (ready == TRUE)
    {
        /* 鍵を読む前に、プロセスを分ける。あとだと、鍵の写しが残る（SWR-047）。
         * 手で時計を進めるときは、保存の終わりを待つ。試験の結果が、保存の速さで変わらないため */
        ready = EcuMStored_StartSaving(manual);
    }
    else
    {
        /* 理由は、失敗した所で出した（下の2つも同じ） */
    }
    if (ready == TRUE)
    {
        ready = EcuMStored_Read();
    }
    else
    {
        /* 同上 */
    }
    if (ready == TRUE)
    {
        ready = PrepareCan();
    }
    else
    {
        /* 同上 */
    }
    return ready;
}

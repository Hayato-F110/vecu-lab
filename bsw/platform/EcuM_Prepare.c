/* 起動のときの、部品の準備。失敗したら、理由を標準エラーに書いて止める */
#include "EcuM_Prepare.h"

#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Csm.h"
#include "EcuM_Memory.h"
#include "EcuM_Output.h"
#include "EcuM_Standard.h"
#include "KeyM.h"
#include "NvM.h"
#include "NvM_Folder.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"

#define CAN_VARIABLE ("VECU_CAN_IF")
#define DEFAULT_CAN ("vcan0")

/* 標準エラーに書く文。先頭は ECU の名前 */
#define PLAIN_FORMAT ("%s: %s\n")
#define PLACE_FORMAT ("%s: %s（%s）\n")
#define SAME_KEY_FORMAT ("%s: 同じ値の鍵がある（鍵の番号 %u と %u）\n")
#define CAN_FORMAT ("%s: CAN の口 %s を開けない\n")
#define NO_KEY ("鍵を読めない")
#define NO_COUNTER ("カウンターを読めない")
#define NO_SAVING ("保存の処理を始められない")
#define NO_STANDARD ("閉じた標準入出力を埋められない")
#define NO_OUTPUT ("標準出力を、待たされない設定にできない")
#define NO_HIDING ("異常終了の記録を止められない")

static void ComplainPlace(const char *reason, const char *place);
static uint8_t PrepareStandard(void);
static uint8_t PrepareOutput(void);
static uint8_t PrepareHiding(void);
static uint8_t PrepareKeys(void);
static uint8_t PrepareCounters(void);
static uint8_t PrepareStored(void);
static uint8_t PrepareCan(void);
static uint8_t PrepareSaving(uint8_t manual);
static uint8_t PrepareConsole(void);

/* 起動できない理由を、標準エラーに書く。書けなくても、終了コードで分かる */
void EcuMPrepare_Complain(const char *reason)
{
    if (reason != NULL)
    {
        (void)fprintf(stderr, PLAIN_FORMAT, Bsw_Ecu.name, reason);
    }
    else
    {
        /* 起きない。呼ぶ側は、いつも理由を渡す */
    }
}

/* 同じ。直す場所（環境変数の名前）も書く */
static void ComplainPlace(const char *reason, const char *place)
{
    if ((reason != NULL) && (place != NULL))
    {
        (void)fprintf(stderr, PLACE_FORMAT, Bsw_Ecu.name, reason, place);
    }
    else
    {
        /* 起きない。呼ぶ側は、いつも両方を渡す */
    }
}

/* 鍵を読み、同じ値の鍵がないことを確かめる。失敗したら、理由を標準エラーに出して false */
static uint8_t PrepareKeys(void)
{
    static uint8_t first;
    static uint8_t second;
    Std_ReturnType result;
    uint8_t ready;

    ready = FALSE;
    result = Csm_Init();
    if (result != E_OK)
    {
        /* 直す場所は、環境変数の示すフォルダ */
        ComplainPlace(NO_KEY, NVM_KEY_FOLDER);
    }
    else
    {
        result = KeyM_Init(&first, &second);
        if (result == E_OK)
        {
            ready = TRUE;
            /* 鍵がそろった */
        }
        else
        {
            ready = FALSE;
            /* どのファイルを書き直すかが分かるように、番号を出す。値は出さない */
            (void)fprintf(stderr, SAME_KEY_FORMAT, Bsw_Ecu.name, (unsigned int)first, (unsigned int)second);
        }
    }
    first = 0U;
    second = 0U;
    return ready;
}

static uint8_t PrepareCounters(void)
{
    Std_ReturnType result;
    uint8_t ready;

    result = SecPdu_Init();
    if (result == E_OK)
    {
        ready = TRUE;
        /* 読めた */
    }
    else
    {
        ready = FALSE;
        /* 直す場所は、環境変数の示すフォルダ */
        ComplainPlace(NO_COUNTER, NVM_FOLDER);
    }
    return ready;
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
        (void)fprintf(stderr, CAN_FORMAT, Bsw_Ecu.name, interfaceName);
    }
    return ready;
}

/* 手で時計を進めるときは、その場で保存を終える。試験の結果が、保存の速さで変わらないため */
static uint8_t PrepareSaving(uint8_t manual)
{
    Std_ReturnType result;
    uint8_t ready;

    result = E_OK;
    if (manual == FALSE)
    {
        result = NvM_Start();
    }
    else
    {
        /* 裏の処理を使わない */
    }
    if (result == E_OK)
    {
        ready = TRUE;
        /* 始められたか、使わない */
    }
    else
    {
        ready = FALSE;
        EcuMPrepare_Complain(NO_SAVING); /* 直せるのは PC の側 */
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

/* 鍵を読む前に、メモリーの中を見せない設定にする（SWR-047） */
static uint8_t PrepareHiding(void)
{
    uint8_t ready;

    ready = EcuMMemory_Hide();
    if (ready == FALSE)
    {
        EcuMPrepare_Complain(NO_HIDING); /* 直せるのは PC の側 */
    }
    else
    {
        /* 鍵を読んでよい */
    }
    return ready;
}

/* 保存した鍵とカウンター。鍵が正しいと分かってから、カウンターを読む */
static uint8_t PrepareStored(void)
{
    uint8_t ready;

    ready = PrepareHiding();
    if (ready == TRUE)
    {
        ready = PrepareKeys();
    }
    else
    {
        /* 理由は、失敗した所で出した。鍵を読まない */
    }
    if (ready == TRUE)
    {
        ready = PrepareCounters();
    }
    else
    {
        /* 理由は、失敗した所で出した */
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

/* 基本ソフトを、下の層が使えるようになった順に準備する。1つでも失敗したら、理由を標準エラーに出して false。
 * 標準エラーに書けなくても、終了コードで分かる */
uint8_t EcuMPrepare_All(uint8_t manual)
{
    uint8_t ready;

    BswM_Init();
    Rte_Start();
    ready = PrepareConsole();
    if (ready == TRUE)
    {
        ready = PrepareStored();
    }
    else
    {
        /* 理由は、失敗した所で出した（下の2つも同じ） */
    }
    if (ready == TRUE)
    {
        ready = PrepareCan();
    }
    else
    {
        /* 同上 */
    }
    if (ready == TRUE)
    {
        ready = PrepareSaving(manual);
    }
    else
    {
        /* 同上 */
    }
    return ready;
}

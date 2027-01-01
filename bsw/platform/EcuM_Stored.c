/* 起動のときの、電源を切っても残す値（鍵とカウンター）の準備 */
#include "EcuM_Stored.h"

#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */

#include "Bsw_Cfg.h"
#include "Csm.h"
#include "EcuM_Memory.h"
#include "EcuM_Prepare.h"
#include "KeyM.h"
#include "NvM.h"
#include "NvM_Folder.h"
#include "SecPdu.h"

/* 標準エラーに書く文。先頭は ECU の名前 */
#define COUNTER_FORMAT ("%s: カウンターを読めない（%s）\n")
#define NO_LOCK_FORMAT                                                                                       \
    ("%s: 保存先の錠を取れない（%s の lock_%s）。前の保存が終わらないか、同じ ECU が動いている\n")
#define KEY_FORMAT ("%s: 鍵を読めない（%s）\n")
#define SAME_KEY_FORMAT ("%s: 同じ値の鍵がある（鍵の番号 %u と %u）\n")
#define NO_SAVING ("保存の処理を始められない")
#define NO_HIDING ("異常終了の記録を止められない")

static void ReportCounters(void);
static uint8_t PrepareLock(void);
static uint8_t PrepareHiding(void);
static uint8_t PrepareKeys(void);
static uint8_t PrepareCounters(void);

static void ReportCounters(void)
{
    /* 直す場所は、環境変数の示すフォルダ。書けなくても、終了コードで分かる（下の関数も同じ） */
    (void)fprintf(stderr, COUNTER_FORMAT, Bsw_Ecu.name, NVM_FOLDER); /* 書けなくても、終了コードで分かる */
}

/* 保存先の錠（SWR-048）。保存のプロセスより先に取り、同じ錠を分け合う */
static uint8_t PrepareLock(void)
{
    Std_ReturnType result;
    uint8_t ready;

    result = NvM_Lock();
    ready = FALSE;
    if (result == E_OK)
    {
        ready = TRUE;
    }
    else if (result == E_NO_DATA)
    {
        ReportCounters();
    }
    else
    {
        /* 待てば直ることもある。書けなくても、終了コードで分かる */
        (void)fprintf(stderr, NO_LOCK_FORMAT, Bsw_Ecu.name, NVM_FOLDER, Bsw_Ecu.name);
    }
    return ready;
}

uint8_t EcuMStored_StartSaving(uint8_t waits)
{
    Std_ReturnType result;
    uint8_t ready;

    ready = PrepareLock();
    if (ready == TRUE)
    {
        result = NvM_Start(waits);
        if (result != E_OK)
        {
            ready = FALSE;
            EcuMPrepare_Complain(NO_SAVING); /* 直せるのは PC の側 */
        }
        else
        {
            /* 始められた */
        }
    }
    else
    {
        /* 理由は、失敗した所で出した */
    }
    return ready;
}

/* 鍵を読み、同じ値の鍵がないことを確かめる。失敗したら、理由を標準エラーに出して FALSE */
static uint8_t PrepareKeys(void)
{
    static uint8_t first;
    static uint8_t second;
    Std_ReturnType result;
    unsigned int firstId;
    unsigned int secondId;
    uint8_t ready;

    ready = FALSE;
    result = Csm_Init();
    if (result != E_OK)
    {
        /* 直す場所は、環境変数の示すフォルダ。書けなくても、終了コードで分かる */
        (void)fprintf(stderr, KEY_FORMAT, Bsw_Ecu.name, NVM_KEY_FOLDER);
    }
    else
    {
        result = KeyM_Init(&first, &second);
        if (result == E_OK)
        {
            ready = TRUE; /* 鍵がそろった */
        }
        else
        {
            /* どのファイルを書き直すかが分かるように、番号を出す。値は出さない */
            firstId = first;
            secondId = second;
            /* 書けなくても、終了コードで分かる */
            (void)fprintf(stderr, SAME_KEY_FORMAT, Bsw_Ecu.name, firstId, secondId);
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
    }
    else
    {
        ready = FALSE;
        ReportCounters();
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

/* 鍵が正しいと分かってから、カウンターを読む */
uint8_t EcuMStored_Read(void)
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

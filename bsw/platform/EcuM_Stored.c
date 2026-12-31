/* 起動のときの、電源を切っても残す値（鍵とカウンター）の準備 */
#include "EcuM_Stored.h"

#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */

#include "Bsw_Cfg.h"
#include "Csm.h"
#include "EcuM_Memory.h"
#include "KeyM.h"
#include "NvM.h"
#include "NvM_Folder.h"
#include "SecPdu.h"

static void ReportCounters(void);
static bool PrepareLock(void);
static bool PrepareHiding(void);
static bool PrepareKeys(void);
static bool PrepareCounters(void);

static void ReportCounters(void)
{
    /* 直す場所は、環境変数の示すフォルダ。書けなくても、終了コードで分かる（下の関数も同じ） */
    (void)fprintf(stderr, "%s: カウンターを読めない（%s）\n", Bsw_Ecu.name, NVM_FOLDER);
}

/* 保存先の錠（SWR-048）。保存のプロセスより先に取り、同じ錠を分け合う */
static bool PrepareLock(void)
{
    Std_ReturnType result;
    bool ready;

    result = NvM_Lock();
    ready = (result == E_OK);
    if (result == E_NO_DATA)
    {
        ReportCounters();
    }
    else if (ready == false)
    {
        /* 待てば直ることもある。書けなくても、終了コードで分かる */
        (void)fprintf(
            stderr,
            "%s: 保存先の錠を取れない（%s の lock_%s）。前の保存が終わらないか、同じ ECU が動いている\n",
            Bsw_Ecu.name, NVM_FOLDER, Bsw_Ecu.name);
    }
    else
    {
        /* 取れた */
    }
    return ready;
}

bool EcuMStored_StartSaving(bool waits)
{
    Std_ReturnType result;
    bool ready;

    ready = PrepareLock();
    if (ready == true)
    {
        result = NvM_Start(waits);
        ready = (result == E_OK);
        if (ready == false)
        {
            (void)fprintf(stderr, "%s: 保存の処理を始められない\n", Bsw_Ecu.name); /* 直せるのは PC の側 */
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

/* 鍵を読み、同じ値の鍵がないことを確かめる。失敗したら、理由を標準エラーに出して false */
static bool PrepareKeys(void)
{
    static uint8_t first;
    static uint8_t second;
    Std_ReturnType result;
    bool ready;

    ready = false;
    result = Csm_Init();
    if (result != E_OK)
    {
        /* 直す場所は、環境変数の示すフォルダ */
        (void)fprintf(stderr, "%s: 鍵を読めない（%s）\n", Bsw_Ecu.name, NVM_KEY_FOLDER);
    }
    else
    {
        result = KeyM_Init(&first, &second);
        ready = (result == E_OK);
        if (ready == false)
        {
            /* どのファイルを書き直すかが分かるように、番号を出す。値は出さない */
            (void)fprintf(stderr, "%s: 同じ値の鍵がある（鍵の番号 %u と %u）\n", Bsw_Ecu.name,
                          (unsigned int)first, (unsigned int)second);
        }
        else
        {
            /* 鍵がそろった */
        }
    }
    return ready;
}

static bool PrepareCounters(void)
{
    Std_ReturnType result;
    bool ready;

    result = SecPdu_Init();
    ready = (result == E_OK);
    if (ready == false)
    {
        ReportCounters();
    }
    else
    {
        /* 読めた */
    }
    return ready;
}

/* 鍵を読む前に、メモリーの中を見せない設定にする（SWR-047） */
static bool PrepareHiding(void)
{
    bool ready;

    ready = EcuMMemory_Hide();
    if (ready == false)
    {
        (void)fprintf(stderr, "%s: 異常終了の記録を止められない\n", Bsw_Ecu.name); /* 直せるのは PC の側 */
    }
    else
    {
        /* 鍵を読んでよい */
    }
    return ready;
}

/* 鍵が正しいと分かってから、カウンターを読む */
bool EcuMStored_Read(void)
{
    bool ready;

    ready = PrepareHiding();
    if (ready == true)
    {
        ready = PrepareKeys();
    }
    else
    {
        /* 理由は、失敗した所で出した。鍵を読まない */
    }
    if (ready == true)
    {
        ready = PrepareCounters();
    }
    else
    {
        /* 理由は、失敗した所で出した */
    }
    return ready;
}

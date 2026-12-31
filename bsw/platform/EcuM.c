/* 起動と、PC の上の時計。入力の行は EcuM_Input.c、出力の行は EcuM_Output.c */
#include "EcuM.h"

#include <signal.h> /* cppcheck-suppress misra-c2012-21.5 ; DEV-005 */
#include <stddef.h>
#include <stdio.h> /* cppcheck-suppress misra-c2012-21.6 ; DEV-009 */
#include <stdlib.h>
#include <string.h>
#include <time.h> /* cppcheck-suppress misra-c2012-21.10 ; DEV-011 */

#include <poll.h>
#include <unistd.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Challenge.h"
#include "Csm.h"
#include "EcuM_Input.h"
#include "EcuM_Memory.h"
#include "EcuM_Output.h"
#include "EcuM_Standard.h"
#include "KeyM.h"
#include "NvM.h"
#include "NvM_Folder.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"

#define NS_PER_MS (1000000U)
#define NS_PER_S (1000000000U)
#define OPTION_AT (1U) /* argv の中の、引数の位置。0 はプログラムの名前 */

static bool Running;
static bool ManualMode;
static uint64_t Deadline; /* 次の周期を始める時刻（ns）。CLOCK_MONOTONIC の値 */

static uint64_t ReadClock(void);
static void WaitForInput(void);
static void AdvanceDeadline(void);
static void RunRealTime(void);
static void Run(void);
static bool PrepareStandard(void);
static bool PrepareOutput(void);
static bool PrepareHiding(void);
static bool PrepareKeys(void);
static void ReportCounters(void);
static bool PrepareCounters(void);
static bool PrepareStored(void);
static bool PrepareCan(void);
static bool PrepareLock(void);
static bool PrepareSaving(void);
static bool PrepareConsole(void);
static bool Prepare(void);
static bool IsManual(char *const argv[]);
static Std_ReturnType StartOs(void);
static void Stop(void);

void EcuM_RunOneTick(void)
{
    Os_AdvanceTick();      /* 受信のあとに進めると、SWC から数えた時間が1周期長くなる */
    SecPdu_MainFunction(); /* 前の周期までに保存できた分。新しく届いた分より先に渡す */
    CanIf_MainFunction();
    Challenge_MainFunction();
    Os_RunTick();
    EcuMOutput_MainFunction();
}

static uint64_t ReadClock(void)
{
    static struct timespec now;
    uint64_t time;

    (void)clock_gettime(CLOCK_MONOTONIC, &now); /* この時計は Linux に必ずある。失敗しない */
    time = ((uint64_t)now.tv_sec * NS_PER_S) + (uint64_t)now.tv_nsec;
    return time;
}

/* 締め切りまで眠る。入力が届いたら、起きて読む */
static void WaitForInput(void)
{
    static struct pollfd input;
    static struct timespec left;
    uint64_t now;
    uint64_t rest;
    int count;
    bool arrived;

    now = ReadClock();
    input.fd = STDIN_FILENO;
    input.events = POLLIN;
    input.revents = 0;
    left.tv_sec = 0; /* 待つのは1周期（66 ms まで）なので、いつも1秒より短い */
    left.tv_nsec = 0;
    if (Deadline > now)
    {
        rest = Deadline - now;
        left.tv_nsec = (long)rest;
    }
    else
    {
        /* もう過ぎている。待たない */
    }
    count = ppoll(&input, 1U, &left, NULL);
    arrived = (count > 0) && (input.revents != 0);
    if (arrived == true)
    {
        Running = EcuMInput_Read(ManualMode);
    }
    else
    {
        /* 入力がない。または、時間が来た */
    }
}

/* 次の締め切りは「前の締め切り＋周期」。処理時間の分だけ遅れがたまることを防ぐ */
static void AdvanceDeadline(void)
{
    uint64_t period;
    uint64_t latest;

    period = (uint64_t)Bsw_Ecu.tickMs * NS_PER_MS;
    latest = UINT64_MAX - period;
    if (Deadline <= latest)
    {
        Deadline += period;
    }
    else
    {
        /* 起きない。PC を起動してから約584年かかる */
    }
}

/* 1回分：入力か締め切りを待ち、締め切りが来ていれば1周期を動かす */
static void RunRealTime(void)
{
    uint64_t now;
    bool isDue;

    WaitForInput();
    now = ReadClock();
    isDue = Running && (now >= Deadline);
    if (isDue == true)
    {
        EcuM_RunOneTick();
        AdvanceDeadline();
    }
    else
    {
        /* まだ周期の途中か、終わりの合図が来た */
    }
}

/* OS が動き始めてから、終わりの合図まで */
static void Run(void)
{
    EcuMOutput_Ready();
    Deadline = ReadClock();
    for (;;) /* ECU の主ループ。わざと無限にするのは、ここと、OS のタスク、保存のプロセスだけ */
    {
        if (Running == false)
        {
            break; /* 終わるのは PC の試験だけ。実機は、電源が切れるまで動く */
        }
        else if (ManualMode == true)
        {
            Running = EcuMInput_Read(ManualMode);
        }
        else
        {
            RunRealTime();
        }
    }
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

/* 直す場所は、環境変数の示すフォルダ */
static void ReportCounters(void)
{
    (void)fprintf(stderr, "%s: カウンターを読めない（%s）\n", Bsw_Ecu.name, NVM_FOLDER);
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

static bool PrepareCan(void)
{
    const char *interfaceName;
    Std_ReturnType result;
    bool ready;

    interfaceName = getenv("VECU_CAN_IF"); /* cppcheck-suppress misra-c2012-21.8 ; DEV-010 */
    if (interfaceName == NULL)
    {
        interfaceName = "vcan0";
    }
    else
    {
        /* 環境変数の示す口を使う */
    }
    result = CanIf_Init(interfaceName);
    ready = (result == E_OK);
    if (ready == false)
    {
        /* 口がないか、CAN FD を使えない */
        (void)fprintf(stderr, "%s: CAN の口 %s を開けない\n", Bsw_Ecu.name, interfaceName);
    }
    else
    {
        /* 開けた */
    }
    return ready;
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

/* 保存のプロセスを作る。手で時計を進めるときは、頼んだ所で終わりを待つ。試験の結果が、保存の速さで変わらないため
 */
static bool PrepareSaving(void)
{
    Std_ReturnType result;
    bool ready;

    ready = PrepareLock();
    result = E_NOT_OK;
    if (ready == true)
    {
        result = NvM_Start(ManualMode);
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

/* 閉じた標準入力・標準出力・標準エラーを埋める。ほかのファイルや CAN の口を開く前に呼ぶ（SWR-045） */
static bool PrepareStandard(void)
{
    bool ready;

    ready = EcuMStandard_Fill();
    if (ready == false)
    {
        (void)fprintf(stderr, "%s: 閉じた標準入出力を埋められない\n", Bsw_Ecu.name); /* 直せるのは PC の側 */
    }
    else
    {
        /* 3つとも開いている */
    }
    return ready;
}

static bool PrepareOutput(void)
{
    Std_ReturnType result;
    bool ready;

    result = EcuMOutput_Init();
    ready = (result == E_OK);
    if (ready == false)
    {
        /* このまま動くと、読まれない出力に待たされて、施錠が止まりうる */
        (void)fprintf(stderr, "%s: 標準出力を、待たされない設定にできない\n", Bsw_Ecu.name);
    }
    else
    {
        /* 使える */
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

/* 保存した鍵とカウンター。鍵が正しいと分かってから、カウンターを読む */
static bool PrepareStored(void)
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

/* 標準入力・標準出力・標準エラー。ほかのファイルや CAN の口を開く前に準備する */
static bool PrepareConsole(void)
{
    bool ready;

    ready = PrepareStandard();
    if (ready == true)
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
static bool Prepare(void)
{
    bool ready;

    BswM_Init();
    Rte_Start();
    ready = PrepareConsole();
    if (ready == true)
    {
        ready = PrepareSaving(); /* 鍵を読む前に、プロセスを分ける。あとだと、鍵の写しが残る（SWR-047） */
    }
    else
    {
        /* 理由は、失敗した所で出した（下の2つも同じ） */
    }
    if (ready == true)
    {
        ready = PrepareStored();
    }
    else
    {
        /* 同上 */
    }
    if (ready == true)
    {
        ready = PrepareCan();
    }
    else
    {
        /* 同上 */
    }
    return ready;
}

/* 引数が --manual の1つだけか */
/* cppcheck-suppress constParameter ; DEV-007：main の argv の型は、C の標準が決めている */
static bool IsManual(char *const argv[])
{
    int difference;
    bool manual;

    manual = (argv != NULL) && (argv[0] != NULL) && (argv[OPTION_AT] != NULL);
    if (manual == true)
    {
        difference = strcmp(argv[OPTION_AT], "--manual");
        manual = (difference == 0) && (argv[OPTION_AT + 1U] == NULL);
    }
    else
    {
        /* 引数がない。本当の時計で動く */
    }
    return manual;
}

/* OS を始め、終わりの合図まで動かす */
static Std_ReturnType StartOs(void)
{
    Std_ReturnType result;

    result = Os_Start(&Run);
    if (result != E_OK)
    {
        /* 書けなくても、終了コードで分かる */
        (void)fprintf(stderr, "%s: OS を始められない\n", Bsw_Ecu.name);
    }
    else
    {
        /* 終わりの合図が来て、止まった */
    }
    return result;
}

/* 後始末。保存が終わってから鍵を消す。鍵を持たなくなったら、のぞける設定に戻す。
 * 戻さないと、終わりに動くメモリーの検査（試験のときだけ）が失敗する */
static void Stop(void)
{
    NvM_Stop();
    NvM_Unlock();
    SecPdu_DeInit();
    Csm_DeInit();
    EcuMMemory_Show();
}

Std_ReturnType EcuM_Run(char *const argv[])
{
    Std_ReturnType result;
    bool ready;

    result = E_NOT_OK;
    /* 出力の読み手がいなくなっても、終わらずに動き続ける（SWR-044）。起動の失敗の理由を書く前に設定する。
     * 書き込みは失敗を返すだけになる。SIGPIPE に対しては失敗しないので、結果を見ない */
    (void)signal(SIGPIPE, SIG_IGN);
    Running = true;
    ManualMode = false;
    if (argv != NULL)
    {
        ManualMode = IsManual(argv);
    }
    else
    {
        /* 引数がない。本当の時計で動く */
    }
    ready = Prepare();
    if (ready == true)
    {
        result = StartOs();
    }
    else
    {
        /* 理由は、失敗した所で出した。OS を始めずに終わる */
    }
    Stop();
    return result;
}

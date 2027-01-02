/* PC の上の時計と、始まりから終わりまでの流れ。部品の準備は EcuM_Prepare.c、入力の行は EcuM_Input.c、
 * 出力の行は EcuM_Output.c */
#include "EcuM.h"

#include <signal.h> /* cppcheck-suppress misra-c2012-21.5 ; DEV-005 */
#include <stddef.h>
#include <string.h>
#include <time.h> /* cppcheck-suppress misra-c2012-21.10 ; DEV-011 */

#include <poll.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Challenge.h"
#include "Csm.h"
#include "Dem.h"
#include "EcuM_Input.h"
#include "EcuM_Memory.h"
#include "EcuM_Output.h"
#include "EcuM_Prepare.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"

#define NS_PER_MS (1000000U)
#define NS_PER_S (1000000000U)
/* これ以上遅れたら、遅れた周期を動かさない。いちばん短い期限（200 ms）の半分 */
#define LATE_LIMIT_MS (100U)
/* 番号を進めるのは、この時間の分まで。どの期限よりも長いので、止まる前の値は全部、期限切れになる */
#define SKIP_LIMIT_MS (1000U)
/* argv の中の位置 */
#define PROGRAM_AT (0U)
#define OPTION_AT (1U)
#define END_AT (2U) /* 引数が1つだけなら、ここが NULL */
#define MANUAL_OPTION ("--manual")
#define SAME_TEXT (0) /* strcmp の、同じときの値 */
#define NO_EVENT (0)  /* poll の、何も起きていないときの値 */
#define ONE_INPUT (1U)
#define NO_OS ("OS を始められない")
#define CLOCK_NAME ("clock")
#define UNSAVED ("保存の処理が終わらない")

static uint64_t ReadClock(void);
static uint32_t CountDeadlines(uint64_t late);
static uint8_t IsTooLate(uint64_t now);
static void SkipMissedCycles(void);
static void WaitForInput(void);
static void AdvanceDeadline(void);
static void RunRealTime(void);
static uint8_t IsManual(char *const argv[]);
static Std_ReturnType StartOs(void);
static Std_ReturnType Stop(Std_ReturnType result);

static const struct timespec NoTime = {0};

static uint8_t Running;
static uint8_t ManualMode;
static uint64_t Deadline; /* 次の周期を始める時刻（ns）。CLOCK_MONOTONIC の値 */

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
    now = NoTime;
    return time;
}

/* late だけ遅れた間に来ていた締め切りの数。SKIP_LIMIT_MS の分で打ち切る。長く止まっても、数える時間が延びない
 */
static uint32_t CountDeadlines(uint64_t late)
{
    uint64_t period;
    uint64_t end;
    uint64_t at;
    uint32_t count;

    period = (uint64_t)Bsw_Ecu.tickMs * NS_PER_MS;
    end = (uint64_t)SKIP_LIMIT_MS * NS_PER_MS;
    if (late < end)
    {
        end = late + 1U; /* ちょうど今の締め切りも数える */
    }
    else
    {
        /* 打ち切る */
    }
    count = 0U;
    for (at = 0U; at < end; at += period)
    {
        if (count < SKIP_LIMIT_MS)
        {
            count++;
        }
        else
        {
            /* 起きない。1周期は 1 ms 以上 */
        }
    }
    return count;
}

/* now の時点で、遅れた周期を動かさない線を超えているか */
static uint8_t IsTooLate(uint64_t now)
{
    uint64_t late;
    uint64_t limit;
    uint8_t tooLate;

    limit = (uint64_t)LATE_LIMIT_MS * NS_PER_MS;
    late = 0U;
    if (now > Deadline)
    {
        late = now - Deadline;
    }
    else
    {
        /* 締め切りの前に、入力で起きた */
    }
    if (late >= limit)
    {
        tooLate = TRUE;
    }
    else
    {
        tooLate = FALSE;
    }
    return tooLate;
}

/* ECU が止まっていて大きく遅れたら、遅れた周期を動かさず、番号だけを進める（SWR-049）。
 * 続けて動かすと、届いていた入力まで古いとみなし、先に読んだ古い入力で決めてしまう。
 * 次の締め切りは1周期あと。それまでに、たまった入力を読み切る */
static void SkipMissedCycles(void)
{
    uint64_t now;
    uint64_t delay;
    uint32_t missed;
    uint8_t tooLate;

    now = ReadClock();
    tooLate = IsTooLate(now);
    if (tooLate == TRUE)
    {
        delay = now - Deadline; /* 線を超えているので、now は締め切りより後 */
        missed = CountDeadlines(delay);
        Os_SkipTicks(missed);
        Rte_OnCyclesSkipped(missed);
        Deadline = now;
        AdvanceDeadline();
        Dem_Report(DEM_CYCLES_SKIPPED, CLOCK_NAME);
    }
    else
    {
        /* 小さい遅れは、続けて動かして追いつく。10秒がずれない */
    }
}

/* 締め切りまで眠る。入力が届いたら、起きて読む */
static void WaitForInput(void)
{
    static const struct pollfd noInput = {0};
    static struct pollfd input;
    static struct timespec left;
    uint64_t now;
    uint64_t rest;
    int count;

    now = ReadClock();
    input.fd = STDIN_FILENO;
    input.events = POLLIN;
    input.revents = 0;
    left = NoTime; /* 待つのは1周期（66 ms まで）なので、秒の欄はいつも 0 */
    if (Deadline > now)
    {
        rest = Deadline - now;
        left.tv_nsec = (long)rest;
    }
    else
    {
        /* もう過ぎている。待たない */
    }
    count = ppoll(&input, ONE_INPUT, &left, NULL);
    SkipMissedCycles(); /* 読む前に進める。読んだ値に、進めたあとの番号が付く */
    if ((count > NO_EVENT) && (input.revents != NO_EVENT))
    {
        Running = EcuMInput_Read(ManualMode);
    }
    else
    {
        /* 入力がない。または、時間が来た */
    }
    input = noInput;
    left = NoTime;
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
    uint8_t tooLate;

    WaitForInput();
    now = ReadClock();
    tooLate = IsTooLate(now); /* 読んでいる間に止まると、読んだ値は古い。動かさず、次の回で番号を進める */
    if ((Running == TRUE) && (now >= Deadline) && (tooLate == FALSE))
    {
        EcuM_RunOneTick();
        AdvanceDeadline();
    }
    else
    {
        /* まだ周期の途中か、終わりの合図が来た */
    }
}

/* OS が動き始めてから、終わりの合図まで。OS の層が、この名前で呼ぶ */
void Os_MainBody(void)
{
    EcuMOutput_Ready();
    Deadline = ReadClock();
    for (;;) /* ECU の主ループ。わざと無限にするのは、ここと、OS のタスク、保存のプロセスだけ */
    {
        if (Running == FALSE)
        {
            break; /* 終わるのは PC の試験だけ。実機は、電源が切れるまで動く */
        }
        else if (ManualMode == TRUE)
        {
            Running = EcuMInput_Read(ManualMode);
        }
        else
        {
            RunRealTime();
        }
    }
}

/* 引数が --manual の1つだけか */
/* cppcheck-suppress constParameter ; DEV-007：main の argv の型は、C の標準が決めている */
static uint8_t IsManual(char *const argv[])
{
    const char *option;
    const char *rest;
    int difference;
    uint8_t manual;

    option = NULL;
    rest = NULL;
    difference = 1;
    if ((argv != NULL) && (argv[PROGRAM_AT] != NULL))
    {
        option = argv[OPTION_AT];
    }
    else
    {
        /* プログラムの名前もない */
    }
    if (option != NULL)
    {
        rest = argv[END_AT];
        difference = strcmp(option, MANUAL_OPTION);
    }
    else
    {
        /* 引数がない。本当の時計で動く */
    }
    if ((difference == SAME_TEXT) && (rest == NULL))
    {
        manual = TRUE;
    }
    else
    {
        manual = FALSE;
    }
    return manual;
}

/* OS を始め、終わりの合図まで動かす */
static Std_ReturnType StartOs(void)
{
    Std_ReturnType result;

    result = Os_Start();
    if (result != E_OK)
    {
        EcuMPrepare_Complain(NO_OS);
    }
    else
    {
        /* 終わりの合図が来て、止まった */
    }
    return result;
}

/* 後始末。保存が終わってから鍵を消す。鍵を持たなくなったら、のぞける設定に戻す。
 * 戻さないと、終わりに動くメモリーの検査（試験のときだけ）が失敗する */
static Std_ReturnType Stop(Std_ReturnType result)
{
    Std_ReturnType saved;
    Std_ReturnType last;

    last = result;
    saved = NvM_Stop();
    if (saved != E_OK)
    {
        /* 記憶装置が答えないなど。待ち続けず、異常を示す終了コードで終わる。書けなくても、それで分かる */
        EcuMPrepare_Complain(UNSAVED);
        last = E_NOT_OK;
    }
    else
    {
        /* 頼まれた保存は、全部終わった */
    }
    NvM_Unlock();
    SecPdu_DeInit();
    Csm_DeInit();
    EcuMMemory_Show();
    return last;
}

Std_ReturnType EcuM_Run(char *const argv[])
{
    Std_ReturnType result;
    uint8_t ready;

    result = E_NOT_OK;
    /* 出力の読み手がいなくなっても、終わらずに動き続ける（SWR-044）。起動の失敗の理由を書く前に設定する。
     * 書き込みは失敗を返すだけになる。SIGPIPE に対しては失敗しないので、結果を見ない */
    (void)signal(SIGPIPE, SIG_IGN);
    Running = TRUE;
    ManualMode = FALSE;
    if (argv != NULL)
    {
        ManualMode = IsManual(argv);
    }
    else
    {
        /* 引数がない。本当の時計で動く */
    }
    ready = EcuMPrepare_All(ManualMode);
    if (ready == TRUE)
    {
        result = StartOs();
    }
    else
    {
        /* 理由は、失敗した所で出した。OS を始めずに終わる */
    }
    result = Stop(result);
    return result;
}

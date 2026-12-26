/* 起動と、PC の上の入出力（標準入出力）。
 * 入力の行：set <io の名前> <値>  /  tick <回数>（--manual のときだけ）  /  quit
 * 出力の行：ready / io <名前> <値> <tick> / event <出来事> <対象> <tick> / done <tick>
 */
#include <ctype.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "Bsw.h"
#include "NvM_Folder.h"

#define LINE_LENGTH (128U)
#define NS_PER_MS (1000000U)
#define NS_PER_S (1000000000U)

#define DECIMAL (10)
/* io の名前は31文字まで。1文字多く読み、長い名前を切り詰めて別の io と取り違えない。
 * sscanf の %32s と同じ数。31文字は設定のスキーマの上限で、tests/gen/test_vecugen.py が突き合わせる */
#define WORD_LENGTH (32U)
#define SET_WITH_VALUE (2) /* 「set 名前 値」の、名前と値を読めた */
#define OPTION_AT (1U)     /* argv の中の、引数の位置。0 はプログラムの名前 */
#define TICK_COMMAND "tick "
#define TICK_LENGTH (sizeof(TICK_COMMAND) - 1U)

static bool Running;
static bool Manual;
static uint64_t Deadline; /* 次の周期を始める時刻（ns）。CLOCK_MONOTONIC の値 */

static void Flush(void);
static void RunOneTick(void);
static bool ParseNumber(const char *text, unsigned long *value);
static uint8_t ParseIoValue(const char *text);
static void SetIo(const char *name, uint8_t value);
static void HandleLine(const char *line);
static void ReadInput(void);
static uint64_t ReadClock(void);
static void WaitForInput(void);
static void AdvanceDeadline(void);
static void RunRealTime(void);
static void Run(void);
static bool PrepareKeys(void);
static bool Prepare(void);
static bool IsManual(char *const argv[]);

/* 標準出力は試験が読むもの。書けなくても、錠の動きは変えない */
static void Flush(void)
{
    (void)fflush(stdout); /* 同上 */
}

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result;

    result = E_NOT_OK;
    if (ioIndex < Bsw_Ecu.ioCount)
    {
        /* 書けないときの扱いは Flush と同じ */
        (void)printf("io %s %u %lu\n", Bsw_IoNames[ioIndex], (unsigned int)value,
                     (unsigned long)Os_GetTick());
        Flush();
        result = E_OK;
    }
    else
    {
        /* 表にない番号。書き出さない */
    }
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    if ((event != NULL) && (source != NULL))
    {
        /* 書けないときの扱いは Flush と同じ */
        (void)printf("event %s %s %lu\n", event, source, (unsigned long)Os_GetTick());
        Flush();
    }
    else
    {
        /* 書くものがない */
    }
}

static void RunOneTick(void)
{
    Os_AdvanceTick();      /* 受信のあとに進めると、SWC から数えた時間が1周期長くなる */
    SecPdu_MainFunction(); /* 前の周期までに保存できた分。新しく届いた分より先に渡す */
    CanIf_MainFunction();
    Challenge_MainFunction();
    Os_RunTick();
}

/* 10進の数だけでできた文字を読む。符号・余分な文字・型に入らない大きさは断る */
static bool ParseNumber(const char *text, unsigned long *value)
{
    static char *end;
    bool ok;

    ok = false;
    if ((text != NULL) && (value != NULL))
    {
        errno = 0;
        *value = strtoul(text, &end, DECIMAL);
        ok = (isdigit((unsigned char)text[0]) != 0) && (*end == '\0') && (errno == 0);
    }
    else
    {
        /* 読むものがない */
    }
    return ok;
}

/* 0〜254 の数だけを読む。それ以外は、どの型にもない値（255）にして、RTE に断らせる */
static uint8_t ParseIoValue(const char *text)
{
    static unsigned long value;

    value = 0U;
    return ((text != NULL) && ParseNumber(text, &value) && (value < UINT8_MAX)) ? (uint8_t)value : UINT8_MAX;
}

static void SetIo(const char *name, uint8_t value)
{
    uint8_t i;
    bool found;

    found = false;
    for (i = 0U; (i < Bsw_Ecu.ioCount) && (name != NULL); i++)
    {
        if (strcmp(Bsw_IoNames[i], name) == 0)
        {
            found = true;
            if (Rte_OnIo(i, value) != E_OK)
            {
                Dem_Report("IO_INVALID", name);
            }
            else
            {
                /* RTE が受け取った */
            }
        }
        else
        {
            /* 別の io。次を見る */
        }
    }
    if (!found)
    {
        Dem_Report("IO_UNKNOWN", "stdin");
    }
    else
    {
        /* 上で渡した */
    }
}

static void HandleLine(const char *line)
{
    unsigned long i;
    static char name[WORD_LENGTH + 1U];
    static char text[WORD_LENGTH + 1U];
    static char extra;
    static unsigned long value;
    int fields;

    value = 0U;
    fields = (line == NULL) ? 0 : sscanf(line, "set %32s %32s %c", name, text, &extra);
    if (line == NULL)
    {
        /* 起きない。ReadInput は、いつも行を渡す */
    }
    else if (fields >= 1)
    {
        /* 値がない・後ろに余分があるときも、行ごと捨てない。捨てると、前の値を信じ続けてしまう */
        SetIo(name, (fields == SET_WITH_VALUE) ? ParseIoValue(text) : UINT8_MAX);
    }
    else if (Manual && (strncmp(line, TICK_COMMAND, TICK_LENGTH) == 0) &&
             ParseNumber(&line[TICK_LENGTH], &value))
    {
        for (i = 0U; i < value; i++)
        {
            RunOneTick();
        }
        /* 書けないときの扱いは Flush と同じ */
        (void)printf("done %lu\n", (unsigned long)Os_GetTick());
        Flush();
    }
    else if (strcmp(line, "quit") == 0)
    {
        Running = false;
    }
    else
    {
        Dem_Report("COMMAND_INVALID", "stdin");
    }
}

/* 届いている分だけを読み、行ごとに分ける。入力が閉じたら終わる */
static void ReadInput(void)
{
    size_t i;
    size_t count;
    static char line[LINE_LENGTH];
    static size_t used;
    static char chunk[LINE_LENGTH];
    ssize_t size;

    size = read(STDIN_FILENO, chunk, sizeof(chunk));
    count = 0U;
    if (size <= 0)
    {
        Running = (size < 0) && (errno == EINTR);
    }
    else
    {
        count = (size_t)size; /* 届いた分を、下で行に分ける */
    }
    for (i = 0U; (i < count) && Running; i++)
    {
        if (chunk[i] == '\n')
        {
            line[used] = '\0';
            used = 0U;
            HandleLine(line);
        }
        else if (used < (sizeof(line) - 1U))
        {
            line[used] = chunk[i];
            used++;
        }
        else
        {
            /* 長すぎる行は、余分な文字を残して、値として読めないようにする */
            line[used - 1U] = '?';
        }
    }
}

static uint64_t ReadClock(void)
{
    static struct timespec now;

    (void)clock_gettime(CLOCK_MONOTONIC, &now); /* この時計は Linux に必ずある。失敗しない */
    return ((uint64_t)now.tv_sec * NS_PER_S) + (uint64_t)now.tv_nsec;
}

/* 締め切りまで眠る。入力が届いたら、起きて読む */
static void WaitForInput(void)
{
    static struct pollfd input;
    static struct timespec left;
    uint64_t now;

    now = ReadClock();
    input.fd = STDIN_FILENO;
    input.events = POLLIN;
    input.revents = 0;
    left.tv_sec = 0; /* 待つのは1周期（66 ms まで）なので、いつも1秒より短い */
    left.tv_nsec = (Deadline > now) ? (long)(Deadline - now) : 0;
    if ((ppoll(&input, 1U, &left, NULL) > 0) && (input.revents != 0))
    {
        ReadInput();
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

    period = (uint64_t)Bsw_Ecu.tickMs * NS_PER_MS;
    if (Deadline <= (UINT64_MAX - period))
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
    WaitForInput();
    if (Running && (ReadClock() >= Deadline))
    {
        RunOneTick();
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
    /* 書けないときの扱いは Flush と同じ */
    (void)printf("ready\n");
    Flush();
    Deadline = ReadClock();
    for (;;) /* ECU の主ループ。わざと無限にするのは、ここと、OS のタスク、保存のスレッドだけ */
    {
        if (!Running)
        {
            break; /* 終わるのは PC の試験だけ。実機は、電源が切れるまで動く */
        }
        else if (Manual)
        {
            ReadInput();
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
    bool ready;

    ready = false;
    if (Csm_Init() != E_OK)
    {
        /* 直す場所は、環境変数の示すフォルダ */
        (void)fprintf(stderr, "%s: 鍵を読めない（" NVM_KEY_FOLDER "）\n", Bsw_Ecu.name);
    }
    else if (KeyM_Init(&first, &second) != E_OK)
    {
        /* どのファイルを書き直すかが分かるように、番号を出す。値は出さない */
        (void)fprintf(stderr, "%s: 同じ値の鍵がある（鍵の番号 %u と %u）\n", Bsw_Ecu.name,
                      (unsigned int)first, (unsigned int)second);
    }
    else
    {
        ready = true;
    }
    return ready;
}

/* 基本ソフトを、下の層が使えるようになった順に準備する。1つでも失敗したら、理由を標準エラーに出して false。
 * 標準エラーに書けなくても、終了コードで分かる */
static bool Prepare(void)
{
    const char *given;
    const char *interfaceName;
    bool ready;

    given = getenv("VECU_CAN_IF");
    interfaceName = (given != NULL) ? given : "vcan0";
    ready = false;
    BswM_Init();
    Rte_Start();
    if (!PrepareKeys())
    {
        /* 理由は、失敗した所で出した */
    }
    else if (SecPdu_Init() != E_OK)
    {
        /* 直す場所は、環境変数の示すフォルダ */
        (void)fprintf(stderr, "%s: カウンターを読めない（" NVM_FOLDER "）\n", Bsw_Ecu.name);
    }
    else if (CanIf_Init(interfaceName) != E_OK)
    {
        /* 口がないか、CAN FD を使えない */
        (void)fprintf(stderr, "%s: CAN の口 %s を開けない\n", Bsw_Ecu.name, interfaceName);
    }
    else if ((!Manual) && (NvM_Start() != E_OK))
    {
        /* 手で時計を進めるときは、その場で保存を終える。試験の結果が、保存の速さで変わらないため */
        (void)fprintf(stderr, "%s: 保存の処理を始められない\n", Bsw_Ecu.name);
    }
    else
    {
        ready = true;
    }
    return ready;
}

/* 引数が --manual の1つだけか */
static bool IsManual(char *const argv[])
{
    bool manual;

    manual = false;
    if ((argv != NULL) && (argv[0] != NULL) && (argv[OPTION_AT] != NULL))
    {
        manual = (strcmp(argv[OPTION_AT], "--manual") == 0) && (argv[OPTION_AT + 1U] == NULL);
    }
    else
    {
        /* 引数がない。本当の時計で動く */
    }
    return manual;
}

Std_ReturnType EcuM_Run(char *const argv[])
{
    Std_ReturnType result;

    result = E_NOT_OK;
    Running = true;
    Manual = (argv != NULL) && IsManual(argv);
    if (!Prepare())
    {
        /* 理由は、失敗した所で出した。OS を始めずに終わる */
    }
    else if (Os_Start(Run) != E_OK)
    {
        /* 書けなくても、終了コードで分かる */
        (void)fprintf(stderr, "%s: OS を始められない\n", Bsw_Ecu.name);
    }
    else
    {
        result = E_OK;
    }
    NvM_Stop();
    return result;
}

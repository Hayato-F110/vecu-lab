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

#define LINE_LENGTH (128U)
#define NS_PER_MS (1000000L)
#define NS_PER_S (1000000000L)

static bool Running = true;
static bool Manual = false;

Std_ReturnType IoHwAb_Write(uint8_t ioIndex, uint8_t value)
{
    Std_ReturnType result = E_NOT_OK;

    if (ioIndex < Bsw_IoCount)
    {
        (void)printf("io %s %u %lu\n", Bsw_IoNames[ioIndex], (unsigned int)value,
                     (unsigned long)Os_GetTick());
        (void)fflush(stdout);
        result = E_OK;
    }
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    (void)printf("event %s %s %lu\n", event, source, (unsigned long)Os_GetTick());
    (void)fflush(stdout);
}

static void RunOneTick(void)
{
    Os_AdvanceTick();      /* 受信のあとに進めると、SWC から数えた時間が1周期長くなる */
    SecPdu_MainFunction(); /* 前の周期までに保存できた分。新しく届いた分より先に渡す */
    CanIf_MainFunction();
    Challenge_MainFunction();
    Os_RunTick();
}

/* 0〜254 の10進の数だけを読む。それ以外は、どの型にもない値（255）にして、RTE に断らせる */
static uint8_t ParseIoValue(const char *text)
{
    char *end = NULL;
    const unsigned long value = strtoul(text, &end, 10);
    const bool ok = (isdigit((unsigned char)text[0]) != 0) && (*end == '\0') && (value < UINT8_MAX);

    return ok ? (uint8_t)value : UINT8_MAX;
}

static void SetIo(const char *name, uint8_t value)
{
    bool found = false;

    for (uint8_t i = 0U; i < Bsw_IoCount; i++)
    {
        if (strcmp(Bsw_IoNames[i], name) == 0)
        {
            found = true;
            if (Rte_OnIo(i, value) != E_OK)
            {
                Dem_Report("IO_INVALID", name);
            }
        }
    }
    if (!found)
    {
        Dem_Report("IO_UNKNOWN", "stdin");
    }
}

static void HandleLine(const char *line)
{
    char name[33]; /* io の名前は31文字まで。長い名前を切り詰めて、別の io と取り違えない */
    char text[33];
    char extra;
    unsigned long value;
    const int fields = sscanf(line, "set %32s %32s %c", name, text, &extra);

    if (fields >= 1)
    {
        /* 値がない・後ろに余分があるときも、行ごと捨てない。捨てると、前の値を信じ続けてしまう */
        SetIo(name, (fields == 2) ? ParseIoValue(text) : UINT8_MAX);
    }
    else if (Manual && (sscanf(line, "tick %lu", &value) == 1))
    {
        for (unsigned long i = 0U; i < value; i++)
        {
            RunOneTick();
        }
        (void)printf("done %lu\n", (unsigned long)Os_GetTick());
        (void)fflush(stdout);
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
    static char line[LINE_LENGTH];
    static size_t used = 0U;
    char chunk[LINE_LENGTH];
    const ssize_t size = read(STDIN_FILENO, chunk, sizeof(chunk));

    if (size <= 0)
    {
        Running = (size < 0) && (errno == EINTR);
    }
    for (ssize_t i = 0; (i < size) && Running; i++)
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

static int MillisecondsUntil(const struct timespec *deadline)
{
    struct timespec now;
    long long ns;

    (void)clock_gettime(CLOCK_MONOTONIC, &now);
    ns = ((long long)(deadline->tv_sec - now.tv_sec) * NS_PER_S) + (deadline->tv_nsec - now.tv_nsec);
    return (ns <= 0) ? 0 : (int)((ns + NS_PER_MS - 1) / NS_PER_MS);
}

static void RunRealTime(void)
{
    struct timespec deadline;

    (void)clock_gettime(CLOCK_MONOTONIC, &deadline);
    while (Running)
    {
        struct pollfd input = {.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
        const int wait = MillisecondsUntil(&deadline);

        if ((poll(&input, 1U, wait) > 0) && (input.revents != 0))
        {
            ReadInput();
        }
        if (Running && (MillisecondsUntil(&deadline) == 0))
        {
            RunOneTick();
            /* 次の締め切りは「前の締め切り＋周期」。処理時間の分だけ遅れがたまることを防ぐ */
            deadline.tv_nsec += (long)Bsw_TickMs * NS_PER_MS;
            while (deadline.tv_nsec >= NS_PER_S)
            {
                deadline.tv_nsec -= NS_PER_S;
                deadline.tv_sec++;
            }
        }
    }
}

/* OS が動き始めてから、終わりの合図まで */
static void Run(void)
{
    (void)printf("ready\n");
    (void)fflush(stdout);
    if (Manual)
    {
        while (Running)
        {
            ReadInput();
        }
    }
    else
    {
        RunRealTime();
    }
}

int EcuM_Run(int argc, char *const argv[])
{
    const char *const interfaceName = (getenv("VECU_CAN_IF") != NULL) ? getenv("VECU_CAN_IF") : "vcan0";
    int status = EXIT_FAILURE;
    uint8_t first = 0U;
    uint8_t second = 0U;

    Manual = (argc == 2) && (strcmp(argv[1], "--manual") == 0);
    BswM_Init();
    if (Csm_Init() != E_OK)
    {
        (void)fprintf(stderr, "%s: 鍵を読めない（VECU_KEY_DIR）\n", Bsw_EcuName);
    }
    else if (KeyM_Init(&first, &second) != E_OK)
    {
        /* どのファイルを書き直すかが分かるように、番号を出す。値は出さない */
        (void)fprintf(stderr, "%s: 同じ値の鍵がある（鍵の番号 %u と %u）\n", Bsw_EcuName, (unsigned int)first,
                      (unsigned int)second);
    }
    else if (SecPdu_Init() != E_OK)
    {
        (void)fprintf(stderr, "%s: カウンターを読めない（VECU_NVM_DIR）\n", Bsw_EcuName);
    }
    else if (CanIf_Init(interfaceName) != E_OK)
    {
        (void)fprintf(stderr, "%s: CAN の口 %s を開けない\n", Bsw_EcuName, interfaceName);
    }
    else if ((!Manual) && (NvM_Start() != E_OK))
    {
        /* 手で時計を進めるときは、その場で保存を終える。試験の結果が、保存の速さで変わらないため */
        (void)fprintf(stderr, "%s: 保存の処理を始められない\n", Bsw_EcuName);
    }
    else if (Os_Start(Run) != E_OK)
    {
        (void)fprintf(stderr, "%s: OS を始められない\n", Bsw_EcuName);
    }
    else
    {
        status = EXIT_SUCCESS;
    }
    NvM_Stop();
    return status;
}

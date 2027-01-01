/* カウンターを保存する、別のプロセスを作る・終わりを待つ。保存の本体は NvM_Worker.c */
#include "NvM_Process.h"

#include <stddef.h>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM_Port.h"
#include "NvM_Worker.h"
#include "Posix.h"

/* 口は2つで1組 */
#define ENDS (2U)
#define ASK_END (0U)  /* 頼む側（ECU） */
#define SAVE_END (1U) /* 保存する側 */
#define NO_PROCESS (-1)
#define NEW_PROCESS (0)   /* fork の結果：分けた、新しいほう */
#define STILL_RUNNING (0) /* waitpid の結果：まだ終わっていない */
#define NORMAL_END (0)
#define ANY_PROTOCOL (0)
#define NOTHING ("/dev/null")

typedef struct
{
    NvM_Port port; /* 頼む側の口。次のプロセスに残さないために覚える */
    pid_t process;
} Worker;

static uint8_t CloseStandard(void);
static void CloseOthers(void);
static void RunWorker(NvM_Port port, uint16_t blockId);
static void Forget(const int *ends);
static void Remember(Worker saver);
static uint8_t Split(const int *ends, uint16_t blockId);
static uint8_t SplitWithPort(uint16_t blockId, NvM_Port *port);

static Worker Workers[BSW_MAX_MESSAGES];
static uint32_t WorkerCount;
static int Nothing; /* 分ける前に開いた /dev/null。分けている間だけ使う */

/* ECU の入力を横取りせず、出力の読み手を待たせない。標準エラーは、試験の道具が誤りを書くために残す */
static uint8_t CloseStandard(void)
{
    int input;
    int output;
    uint8_t ok;

    input = dup2(Nothing, STDIN_FILENO);
    output = dup2(Nothing, STDOUT_FILENO);
    if ((input == STDIN_FILENO) && (output == STDOUT_FILENO))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    (void)close(Nothing); /* 読み書きしない */
    return ok;
}

/* 先に作ったプロセスの口。持ったままだと、ECU が止まっても、そのプロセスに終わりが届かない */
static void CloseOthers(void)
{
    uint32_t i;

    for (i = 0U; i < WorkerCount; i++)
    {
        (void)close(Workers[i].port.file); /* 写しを手放すだけ。失敗しても、続けられることはない */
    }
}

/* 新しいプロセスの側。戻らない。exit だと、写ってきた ECU の出力の残りを、もう一度書いてしまう */
static void RunWorker(NvM_Port port, uint16_t blockId)
{
    uint8_t ready;

    CloseOthers();
    ready = CloseStandard();
    if (ready == TRUE)
    {
        NvMWorker_Serve(port, blockId);
    }
    else
    {
        /* 頼まれる前に終わる。ECU は、口が閉じたことで気づく */
    }
    _exit(NORMAL_END);
}

static void Forget(const int *ends)
{
    if (ends != NULL)
    {
        (void)close(ends[ASK_END]); /* まだ何も書いていない */
        (void)close(ends[SAVE_END]);
    }
    else
    {
        /* 起きない。口は、いつもある */
    }
}

/* 作ったプロセスを数える */
static void Remember(Worker saver)
{
    if (WorkerCount < BSW_MAX_MESSAGES)
    {
        Workers[WorkerCount] = saver;
        WorkerCount++;
    }
    else
    {
        /* 起きない。作る前に確かめている */
    }
}

/* プロセスを分ける。新しいほうは、ここから戻らない */
static uint8_t Split(const int *ends, uint16_t blockId)
{
    Worker saver;
    uint8_t ok;

    saver.process = NO_PROCESS;
    if (ends != NULL)
    {
        saver.process = fork();
    }
    else
    {
        /* 起きない。口は、いつもある */
    }
    ok = FALSE;
    if (saver.process == NEW_PROCESS)
    {
        (void)close(ends[ASK_END]); /* 頼む側の口。持ったままだと、ECU が止まっても終わりが届かない */
        saver.port.file = ends[SAVE_END];
        RunWorker(saver.port, blockId);
    }
    else if (saver.process > NEW_PROCESS)
    {
        ok = TRUE;
        (void)close(ends[SAVE_END]); /* 保存する側の口。持ったままだと、相手が終わっても気づけない */
        saver.port.file = ends[ASK_END];
        Remember(saver);
    }
    else
    {
        Forget(ends);
    }
    return ok;
}

/* 口を作ってから、プロセスを分ける */
static uint8_t SplitWithPort(uint16_t blockId, NvM_Port *port)
{
    static int ends[ENDS];
    uint32_t kind;
    uint32_t i;
    int made;
    uint8_t ok;

    made = POSIX_FAILED;
    if ((port != NULL) && (WorkerCount < BSW_MAX_MESSAGES))
    {
        kind = (uint32_t)SOCK_SEQPACKET | (uint32_t)SOCK_CLOEXEC; /* 1回送った分が、1回で届く */
        made = socketpair(AF_UNIX, (int)kind, ANY_PROTOCOL, ends);
    }
    else
    {
        /* 口を渡す所か、覚える所がない */
    }
    if (made == POSIX_OK)
    {
        ok = Split(ends, blockId);
    }
    else
    {
        ok = FALSE; /* 口を作れない */
    }
    if (ok == TRUE)
    {
        port->file = ends[ASK_END];
    }
    else
    {
        /* 作れない。呼ぶ側が、起動をやめる */
    }
    for (i = 0U; i < ENDS; i++)
    {
        ends[i] = 0;
    }
    return ok;
}

/* /dev/null は、分ける前に開く。分けたあとで開けないと、ECU は気づかずに起動してしまう */
uint8_t NvMProcess_Start(uint16_t blockId, NvM_Port *port)
{
    uint32_t flags;
    uint8_t ok;

    ok = FALSE;
    Nothing = POSIX_FAILED;
    if (port != NULL)
    {
        flags = (uint32_t)O_RDWR | (uint32_t)O_CLOEXEC;
        Nothing = open(NOTHING, (int)flags);
    }
    else
    {
        /* 口を渡す所がない */
    }
    if (Nothing >= FIRST_FILE)
    {
        ok = SplitWithPort(blockId, port);
        (void)close(Nothing); /* 新しいプロセスには、写しがある */
    }
    else
    {
        /* 開けない。呼ぶ側が、起動をやめる */
    }
    return ok;
}

uint8_t NvMProcess_HaveEnded(void)
{
    uint32_t i;
    pid_t ended;
    uint8_t allEnded;

    allEnded = TRUE;
    for (i = 0U; i < WorkerCount; i++)
    {
        ended = NO_PROCESS;
        if (Workers[i].process != NO_PROCESS)
        {
            ended = waitpid(Workers[i].process, NULL, WNOHANG);
        }
        else
        {
            /* 前に、終わったことを確かめた */
        }
        if (ended == STILL_RUNNING)
        {
            allEnded = FALSE;
        }
        else
        {
            Workers[i].process = NO_PROCESS; /* 終わったか、もういない */
        }
    }
    return allEnded;
}

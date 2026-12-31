/* カウンターを保存する、別のプロセスを作る・終わりを待つ。保存の本体は NvM_Worker.c */
#include "NvM_Process.h"

#include <errno.h>
#include <stddef.h>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM_Port.h"
#include "NvM_Worker.h"

#define ENDS (2U) /* 口は2つで1組：0 が頼む側（ECU）、1 が保存する側 */
#define NOTHING ("/dev/null")
#define OPEN_NOTHING (O_RDWR | O_CLOEXEC)
#define PORT_KIND (SOCK_SEQPACKET | SOCK_CLOEXEC) /* 1回送った分が、1回で届く */

typedef struct
{
    NvM_Port port; /* 頼む側の口。次のプロセスに残さないために覚える */
    pid_t process;
} Worker;

static Worker Workers[BSW_MAX_MESSAGES];
static uint32_t WorkerCount;

static bool CloseStandard(void);
static void CloseOthers(void);
static void RunWorker(NvM_Port port, uint16_t blockId);
static void Forget(const int *ends);
static void Remember(Worker saver);
static bool Split(const int *ends, uint16_t blockId);

/* ECU の入力を横取りせず、出力の読み手を待たせない。標準エラーは、試験の道具が誤りを書くために残す */
static bool CloseStandard(void)
{
    int nothing;
    int input;
    int output;
    bool ok;

    nothing = open(NOTHING, OPEN_NOTHING);
    ok = (nothing >= 0);
    if (ok == true)
    {
        input = dup2(nothing, STDIN_FILENO);
        output = dup2(nothing, STDOUT_FILENO);
        ok = (input == STDIN_FILENO) && (output == STDOUT_FILENO);
        (void)close(nothing); /* 読み書きしない */
    }
    else
    {
        /* 開けない。呼ぶ側が、保存せずに終わる */
    }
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
    bool ready;

    CloseOthers();
    ready = CloseStandard();
    if (ready == true)
    {
        NvMWorker_Serve(port, blockId);
    }
    else
    {
        /* 頼まれる前に終わる。ECU は、口が閉じたことで気づく */
    }
    _exit(0);
}

static void Forget(const int *ends)
{
    if (ends != NULL)
    {
        (void)close(ends[0]); /* まだ何も書いていない */
        (void)close(ends[1]);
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
static bool Split(const int *ends, uint16_t blockId)
{
    Worker saver;
    bool ok;

    saver.process = -1;
    if (ends != NULL)
    {
        saver.process = fork();
    }
    else
    {
        /* 起きない。口は、いつもある */
    }
    ok = (saver.process >= 0);
    if (saver.process == 0)
    {
        (void)close(ends[0]); /* 頼む側の口。持ったままだと、ECU が止まっても終わりが届かない */
        saver.port.file = ends[1];
        RunWorker(saver.port, blockId);
    }
    else if (ok == true)
    {
        (void)close(ends[1]); /* 保存する側の口。持ったままだと、相手が終わっても気づけない */
        saver.port.file = ends[0];
        Remember(saver);
    }
    else
    {
        Forget(ends);
    }
    return ok;
}

bool NvMProcess_Start(uint16_t blockId, NvM_Port *port)
{
    static int ends[ENDS];
    int made;
    bool ok;

    made = -1;
    ok = (port != NULL) && (WorkerCount < BSW_MAX_MESSAGES);
    if (ok == true)
    {
        made = socketpair(AF_UNIX, PORT_KIND, 0, ends);
    }
    else
    {
        /* 口を渡す所か、覚える所がない */
    }
    ok = (made == 0);
    if (ok == true)
    {
        ok = Split(ends, blockId);
    }
    else
    {
        /* 口を作れない */
    }
    if (ok == true)
    {
        port->file = ends[0];
    }
    else
    {
        /* 作れない。呼ぶ側が、起動をやめる */
    }
    return ok;
}

void NvMProcess_WaitAll(void)
{
    uint32_t i;

    for (i = 0U; i < WorkerCount; i++)
    {
        pid_t ended;
        int error;
        bool isEnd;

        for (;;)
        {
            errno = 0;
            ended = waitpid(Workers[i].process, NULL, 0);
            error = errno;
            isEnd = (ended >= 0) || (error != EINTR);
            if (isEnd == true)
            {
                break; /* 終わったか、もういない */
            }
            else
            {
                /* OS の時計の合図で起きた。待ち直す */
            }
        }
    }
    WorkerCount = 0U;
}

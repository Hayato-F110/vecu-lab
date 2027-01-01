/* 保存のプロセスの代役。頼みごとを受け、保存する側の本物の本体（NvM_Worker.c）を、同じ流れの中で動かす。
 * nvm_bench.h の Bench_Save の中身 */
#include <stddef.h>
#include <sys/socket.h>
#include <unistd.h>

#include "NvM.h"
#include "NvM_Port.h"
#include "NvM_Process.h"
#include "NvM_Worker.h"
#include "nvm_bench.h"
#include "nvm_calls.h"
#include "unity.h"

#define ENDS (2U)
#define ROOM (32U)

static NvM_Port Worker; /* 保存する側の口 */
static uint8_t HasWorker;

int __real_close(int file); /* テストの道具の口は、呼び出しの数に入れずに閉じる */

static void Pass(int from, int to);
static void ServeOne(void);

uint8_t NvMProcess_Start(uint16_t blockId, NvM_Port *port)
{
    static int ends[ENDS];

    TEST_ASSERT_EQUAL_UINT16(BLOCK, blockId);
    TEST_ASSERT_NOT_NULL(port);
    TEST_ASSERT_EQUAL_INT(0, socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends));
    port->file = ends[0];
    Worker.file = ends[1];
    HasWorker = TRUE;
    return TRUE;
}

uint8_t NvMProcess_HaveEnded(void)
{
    return TRUE; /* 本物のプロセスはない */
}

/* 前のテストの口を閉じ、新しく始める */
void Serve_Reset(void)
{
    if (HasWorker == TRUE)
    {
        (void)__real_close(Worker.file); /* もう使わない */
    }
    else
    {
        /* 最初は、まだない */
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Stop());
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start(FALSE));
}

/* 届いているものを1つ、そのまま渡す */
static void Pass(int from, int to)
{
    static uint8_t bytes[ROOM];
    ssize_t size;

    size = recv(from, bytes, ROOM, MSG_DONTWAIT);
    TEST_ASSERT_GREATER_THAN_INT64(0, size);
    TEST_ASSERT_EQUAL_INT64(size, send(to, bytes, (size_t)size, 0));
}

/* 頼みごとを1つだけ入れた口を本体に渡す。本体は、保存して返事をし、口の終わりを見て戻る */
static void ServeOne(void)
{
    static int inner[ENDS];
    static NvM_Port port;

    TEST_ASSERT_EQUAL_INT(0, socketpair(AF_UNIX, SOCK_SEQPACKET, 0, inner));
    Pass(Worker.file, inner[0]);
    TEST_ASSERT_EQUAL_INT(0, shutdown(inner[0], SHUT_WR));
    port.file = inner[1];
    NvMWorker_Serve(port, BLOCK);
    Pass(inner[0], Worker.file);
    (void)__real_close(inner[0]);  /* 届いた分は、もう渡した */
    (void)__real_close(port.file); /* 同上 */
}

void Bench_Save(uint64_t value, uint8_t both)
{
    NvM_RequestCounter(BLOCK, value, both);
    ServeOne();
}

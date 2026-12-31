/* 保存のプロセスの代役。頼みごとを受け、保存する側の本物の本体（NvM_Worker.c）を、同じ流れの中で動かす。
 * nvm_bench.h の Bench_Save の中身 */
#include <stddef.h>
#include <sys/socket.h>
#include <unistd.h>

#include "NvM.h"
#include "NvM_Process.h"
#include "NvM_Worker.h"
#include "nvm_bench.h"
#include "nvm_calls.h"
#include "unity.h"

#define ENDS (2U)
#define ROOM (32U)
#define NO_FILE (-1)

static int Worker = NO_FILE; /* 保存する側の口 */

static void Pass(int from, int to);
static void ServeOne(void);

bool NvMProcess_Start(uint16_t blockId, int *file)
{
    static int ends[ENDS];

    TEST_ASSERT_EQUAL_UINT16(BLOCK, blockId);
    TEST_ASSERT_NOT_NULL(file);
    TEST_ASSERT_EQUAL_INT(0, socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends));
    *file = ends[0];
    Worker = ends[1];
    return true;
}

void NvMProcess_WaitAll(void)
{
    /* 本物のプロセスはない */
}

/* 前のテストの口を閉じ、新しく始める */
void Serve_Reset(void)
{
    (void)Calls_CloseUncounted(Worker); /* 最初は、まだない */
    NvM_Stop();
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start(false));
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

    TEST_ASSERT_EQUAL_INT(0, socketpair(AF_UNIX, SOCK_SEQPACKET, 0, inner));
    Pass(Worker, inner[0]);
    TEST_ASSERT_EQUAL_INT(0, shutdown(inner[0], SHUT_WR));
    NvMWorker_Serve(inner[1], BLOCK);
    Pass(inner[0], Worker);
    (void)Calls_CloseUncounted(inner[0]);
    (void)Calls_CloseUncounted(inner[1]);
}

void Bench_Save(uint64_t value, bool both)
{
    NvM_RequestCounter(BLOCK, value, both);
    ServeOne();
}

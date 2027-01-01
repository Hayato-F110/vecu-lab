/* reply_bench.h の中身 */
#include "reply_bench.h"

#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM_Process.h"
#include "count.h"
#include "save_request.h"
#include "unity.h"

#define ROOM (32U)
#define ANY_PROTOCOL (0)
#define NO_FLAGS (0)

static NvM_Port Workers[BLOCKS];
static uint32_t Started;
static uint8_t HasEnded;

uint8_t NvMProcess_Start(uint16_t blockId, NvM_Port *port)
{
    uint8_t made;
    uint32_t i;
    static int ends[PORT_ENDS];

    TEST_ASSERT_NOT_NULL(port);
    TEST_ASSERT_LESS_THAN_UINT32(BLOCKS, Started);
    TEST_ASSERT_EQUAL_UINT16(Bsw_Messages[Started].dataId, blockId);
    TEST_ASSERT_EQUAL_INT(0, socketpair(AF_UNIX, SOCK_SEQPACKET, ANY_PROTOCOL, ends));
    port->file = ends[0];
    Workers[Started].file = ends[1];
    Count_Up(&Started);
    made = TRUE;
    for (i = 0U; i < PORT_ENDS; i++)
    {
        ends[i] = 0;
    }
    return made;
}

uint8_t NvMProcess_HaveEnded(void)
{
    return HasEnded;
}

void Worker_Forget(void)
{
    Started = 0U;
}

void Worker_SetEnded(uint8_t ended)
{
    HasEnded = ended;
}

NvM_Port Worker_Port(uint32_t worker)
{
    TEST_ASSERT_LESS_THAN_UINT32(BLOCKS, worker);
    return Workers[worker];
}

void Worker_Close(uint32_t worker)
{
    TEST_ASSERT_LESS_THAN_UINT32(BLOCKS, worker);
    (void)close(Workers[worker].file); /* もう閉じていることもある */
}

void Worker_Send(uint32_t worker, NvM_SaveReply reply, size_t length)
{
    static uint8_t bytes[ROOM];

    NvMMessage_PackReply(bytes, reply);
    TEST_ASSERT_EQUAL_INT64(length, send(Workers[worker].file, bytes, length, NO_FLAGS));
    explicit_bzero(bytes, ROOM);
}

/* 代役：CAN の口。CanIf.c の中の OS の関数（socket など）を、CMakeLists.txt がここの __wrap_ の関数に替える。
 * 引数と戻り値の形は、OS が決めている */
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include "fuzz.h"
#include "rust_parse.h"

#define FAKE_SOCKET (1000)
#define PARSE_RULE ("C-RUST")
#define IN_CYCLE_OPS (OP_BREAK + 1U) /* 同じ周期の2つ目からのフレームは、作るか、壊すかだけ */

int __wrap_socket(int domain, int type, int protocol);
int __wrap_setsockopt(int fd, int level, int name, const void *value, socklen_t length);
int __wrap_ioctl(int fd, unsigned long request, ...);
int __wrap_bind(int fd, const struct sockaddr *address, socklen_t length);
int __wrap_close(int fd);
ssize_t __wrap_read(int fd, void *buffer, size_t size);
ssize_t __wrap_write(int fd, const void *buffer, size_t size);

/* 代役の引数と戻り値の形が、本物と同じか。違えば、ビルドが止まる */
#define SAME_SHAPE(real, fake) (__builtin_types_compatible_p(__typeof__(real), __typeof__(fake)))
_Static_assert(SAME_SHAPE(socket, __wrap_socket), "socket");
_Static_assert(SAME_SHAPE(setsockopt, __wrap_setsockopt), "setsockopt");
_Static_assert(SAME_SHAPE(ioctl, __wrap_ioctl), "ioctl");
_Static_assert(SAME_SHAPE(close, __wrap_close), "close");
_Static_assert(SAME_SHAPE(read, __wrap_read), "read");
_Static_assert(SAME_SHAPE(write, __wrap_write), "write");

static SecPdu_ParseTable MakeTable(void);
static void CompareParsers(const struct canfd_frame *frame);
static void CompareIfNeeded(const struct canfd_frame *frame);
static bool TakeNext(void);
static bool TakeFrame(void);

int __wrap_socket(int domain, int type, int protocol)
{
    int result;

    (void)domain;
    (void)type;
    (void)protocol;
    result = FAKE_SOCKET;
    return result;
}

int __wrap_setsockopt(int fd, int level, int name, const void *value, socklen_t length)
{
    int result;

    (void)fd;
    (void)level;
    (void)name;
    (void)value;
    (void)length;
    result = 0;
    return result;
}

int __wrap_ioctl(int fd, unsigned long request, ...)
{
    int result;

    (void)fd;
    (void)request;
    result = 0;
    return result;
}

int __wrap_bind(int fd, const struct sockaddr *address, socklen_t length)
{
    int result;

    (void)fd;
    (void)address;
    (void)length;
    result = 0;
    return result;
}

int __wrap_close(int fd)
{
    int result;

    (void)fd;
    result = 0;
    return result;
}

/* 設定から、解析に渡す表を作る */
static SecPdu_ParseTable MakeTable(void)
{
    static SecPdu_ParseEntry entries[BSW_MAX_MESSAGES];
    SecPdu_ParseTable table;
    uint32_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        entries[i].canId = Bsw_Messages[i].canId;
        entries[i].payloadLength = Bsw_Messages[i].payloadLength;
        entries[i].isTx = Bsw_Messages[i].isTx;
    }
    table.entries = entries;
    table.length = Bsw_Ecu.messageCount;
    return table;
}

/* 受信の処理へ渡すフレームを、C と Rust の解析に入れて比べる */
static void CompareParsers(const struct canfd_frame *frame)
{
    static uint8_t space[CANFD_MAX_DLEN];
    static SecPdu_ParseResult c;
    static SecPdu_ParseResult rust;
    uint32_t start;
    SecPdu_ParseTable table;
    SecPdu_Frame received;
    bool same;
    bool given;

    given = (frame != NULL);
    Fuzz_Require(given);
    received.canId = frame->can_id;
    received.length = (uint8_t)Fuzz_Min(frame->len, CANFD_MAX_DLEN);
    /* 置き場の終わりにそろえる。長さの先を読めば、置き場の外なので ASan が止める */
    start = CANFD_MAX_DLEN - received.length;
    received.data = &space[start];
    (void)memcpy(&space[start], frame->data, received.length);
    table = MakeTable();
    SecPdu_Parse(table, received, &c);
    Rust_Parse(table, received, &rust);
    same = RustParse_IsSame(c, rust);
    if (same == false)
    {
        Fuzz_Violation(PARSE_RULE, "C と Rust の解析の結果が違う");
    }
    else
    {
        /* 同じ */
    }
}

/* ほかの決まりだけを見るときは比べない（先に見つけて、その決まりの確かめを隠すため） */
static void CompareIfNeeded(const struct canfd_frame *frame)
{
    const FuzzSetup *setup;
    int difference;
    bool given;

    given = (frame != NULL);
    Fuzz_Require(given);
    setup = Fuzz_GetSetup();
    difference = 0;
    if (setup->onlyRule != NULL)
    {
        difference = strcmp(setup->onlyRule, PARSE_RULE);
    }
    else
    {
        /* 全部の決まりを見る */
    }
    if (difference == 0)
    {
        CompareParsers(frame);
    }
    else
    {
        /* 比べない */
    }
}

/* 同じ周期の次のフレーム。前のフレームの処理は終わっているので、そこで照らし合わせる */
static bool TakeNext(void)
{
    Flow *flow;
    bool ready;
    bool running;
    uint8_t op;

    flow = Fuzz_EditFlow();
    ready = flow->hasNext;
    flow->hasNext = false;
    Fuzz_FinishFrame();
    running = Fuzz_IsRunning();
    ready = ready && running;
    if (ready == true)
    {
        Fuzz_UseOperation();
        op = Fuzz_TakePick(IN_CYCLE_OPS);
        ready = Fuzz_MakeFrame(op);
    }
    else
    {
        /* この周期には、もう届かない */
    }
    return ready;
}

static bool TakeFrame(void)
{
    Flow *flow;
    bool ready;

    flow = Fuzz_EditFlow();
    if (flow->hasFirst == true)
    {
        flow->hasFirst = false;
        ready = true;
    }
    else
    {
        ready = TakeNext();
    }
    return ready;
}

ssize_t __wrap_read(int fd, void *buffer, size_t size)
{
    ssize_t result;
    const Flow *flow;
    World *world;
    bool ready;
    bool fits;

    (void)fd;
    fits = (buffer != NULL) && (size >= FRAME_SIZE);
    Fuzz_Require(fits); /* 受け手の置き場が足りない */
    ready = TakeFrame();
    flow = Fuzz_GetFlow();
    world = Fuzz_EditWorld();
    result = -1;
    errno = EAGAIN;
    if (ready == true)
    {
        world->inFlight = true;
        Fuzz_ChooseFailure(flow->current.failure);
        CompareIfNeeded(&flow->current.frame);
        (void)memcpy(buffer, &flow->current.frame, FRAME_SIZE);
        result = (ssize_t)flow->current.size;
        errno = EAGAIN;
    }
    else if (world->readError != 0U)
    {
        errno = (int)world->readError;
    }
    else
    {
        /* 届いていない */
    }
    return result;
}

ssize_t __wrap_write(int fd, const void *buffer, size_t size)
{
    static struct canfd_frame frame;
    ssize_t result;
    const World *world;
    Item *item;
    uint8_t index;
    bool given;

    given = (buffer != NULL) && (size == FRAME_SIZE);
    Fuzz_Require(given);
    (void)memcpy(&frame, buffer, FRAME_SIZE);
    world = Fuzz_GetWorld();
    item = Fuzz_AddActual(ITEM_TX);
    index = Fuzz_IndexOfCanId(frame.can_id, true);
    item->id = frame.can_id;
    item->length = frame.len;
    item->ok = (fd == FAKE_SOCKET) && (world->fail.tx == false);
    (void)memcpy(item->data, frame.data, CANFD_MAX_DLEN);
    if (index < BSW_MAX_MESSAGES)
    {
        item->stored = world->stored[index];
    }
    else
    {
        /* 送るはずのない CAN ID。F-7 で見つかる */
    }
    result = -1;
    if (item->ok == true)
    {
        result = (ssize_t)size;
    }
    else
    {
        /* 送れない */
    }
    return result;
}

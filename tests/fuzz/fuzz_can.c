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
#define TEXT_PARSERS_DIFFER ("C と Rust の解析の結果が違う")

/* bind の引数は、本物では GNU の特別な型なので、そのまま書く */
int __wrap_bind(int fd, const struct sockaddr *address, socklen_t length);
static SecPdu_ParseTable MakeTable(void);
static void CompareParsers(const struct canfd_frame *frame);
static void CompareIfNeeded(const struct canfd_frame *frame);
static uint8_t TakeNext(void);
static uint8_t TakeFrame(void);
static uint64_t StoredFor(uint32_t canId);

/* 本物と同じ型で宣言する。下の代役の形が違えば、コンパイルが止まる */
__typeof__(socket) __wrap_socket;
__typeof__(setsockopt) __wrap_setsockopt;
__typeof__(ioctl) __wrap_ioctl;
__typeof__(close) __wrap_close;
__typeof__(read) __wrap_read;
__typeof__(write) __wrap_write;
static SecPdu_ParseEntry Entries[BSW_MAX_MESSAGES]; /* 解析の表の行。MakeTable が番地を渡す */
static const SecPdu_ParseResult NoResult = {.counter = 0U};
static const struct canfd_frame NoCanFrame = {.can_id = 0U};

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
    SecPdu_ParseTable table;
    uint32_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        Entries[i].canId = Bsw_Messages[i].canId;
        Entries[i].payloadLength = Bsw_Messages[i].payloadLength;
        Entries[i].isTx = Bsw_Messages[i].isTx;
    }
    table.entries = Entries;
    table.length = Bsw_Ecu.messageCount;
    return table;
}

/* 受信の処理へ渡すフレームを、C と Rust の解析に入れて比べる */
static void CompareParsers(const struct canfd_frame *frame)
{
    static SecPdu_ParseResult c;
    static SecPdu_ParseResult rust;
    SecPdu_ParseTable table;
    SecPdu_Frame received;
    uint8_t same;

    if (frame != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    received.canId = frame->can_id;
    received.length = (uint8_t)Fuzz_Min(frame->len, CANFD_MAX_DLEN);
    received.data = RustParse_Fence(frame->data, received.length, received.length);
    table = MakeTable();
    SecPdu_Parse(table, received, &c);
    Rust_Parse(table, received, &rust);
    same = RustParse_IsSame(c, rust);
    if (same == FALSE)
    {
        Fuzz_Violation(PARSE_RULE, TEXT_PARSERS_DIFFER);
    }
    else
    {
        /* 同じ */
    }
    c = NoResult;
    rust = NoResult;
}

/* ほかの決まりだけを見るときは比べない（先に見つけて、その決まりの確かめを隠すため） */
static void CompareIfNeeded(const struct canfd_frame *frame)
{
    const FuzzSetup *setup;
    int difference;

    if (frame != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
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
    if (difference == SAME)
    {
        CompareParsers(frame);
    }
    else
    {
        /* 比べない */
    }
}

/* 同じ周期の次のフレーム。前のフレームの処理は終わっているので、そこで照らし合わせる */
static uint8_t TakeNext(void)
{
    Flow *flow;
    uint8_t ready;
    uint8_t running;
    uint8_t kinds;
    uint8_t op;

    flow = Fuzz_EditFlow();
    ready = flow->hasNext;
    flow->hasNext = FALSE;
    Fuzz_FinishFrame();
    running = Fuzz_IsRunning();
    if ((ready == TRUE) && (running == TRUE))
    {
        ready = TRUE;
    }
    else
    {
        ready = FALSE;
    }
    if (ready == TRUE)
    {
        Fuzz_UseOperation();
        kinds = (uint8_t)(OP_BREAK + 1U); /* 同じ周期の2つ目からのフレームは、作るか、壊すかだけ */
        op = Fuzz_TakePick(kinds);
        ready = Fuzz_MakeFrame(op);
    }
    else
    {
        /* この周期には、もう届かない */
    }
    return ready;
}

static uint8_t TakeFrame(void)
{
    Flow *flow;
    uint8_t ready;

    flow = Fuzz_EditFlow();
    if (flow->hasFirst == TRUE)
    {
        flow->hasFirst = FALSE;
        ready = TRUE;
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
    uint8_t ready;

    (void)fd;
    if ((buffer != NULL) && (size >= CANFD_MTU))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE); /* 受け手の置き場が足りない */
    }
    ready = TakeFrame();
    flow = Fuzz_GetFlow();
    world = Fuzz_EditWorld();
    result = -1;
    errno = EAGAIN;
    if (ready == TRUE)
    {
        world->inFlight = TRUE;
        Fuzz_ChooseFailure(flow->current.failure);
        CompareIfNeeded(&flow->current.frame);
        (void)memcpy(buffer, &flow->current.frame, CANFD_MTU);
        result = (ssize_t)flow->current.size;
        errno = EAGAIN;
    }
    else if (world->readError != NONE)
    {
        errno = (int)world->readError;
    }
    else
    {
        /* 届いていない */
    }
    return result;
}

/* 送った時点で、保存ずみのカウンター */
static uint64_t StoredFor(uint32_t canId)
{
    const World *world;
    uint64_t stored;
    uint8_t index;

    world = Fuzz_GetWorld();
    stored = 0U;
    index = Fuzz_IndexOfCanId(canId, TRUE);
    if (index < BSW_MAX_MESSAGES)
    {
        stored = world->stored[index];
    }
    else
    {
        /* 送るはずのない CAN ID。F-7 で見つかる */
    }
    return stored;
}

ssize_t __wrap_write(int fd, const void *buffer, size_t size)
{
    static struct canfd_frame frame;
    ssize_t result;
    const World *world;
    Item *item;

    if ((buffer != NULL) && (size == CANFD_MTU))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    (void)memcpy(&frame, buffer, CANFD_MTU);
    world = Fuzz_GetWorld();
    item = Fuzz_AddActual(ITEM_TX);
    item->id = frame.can_id;
    item->length = frame.len;
    item->stored = StoredFor(frame.can_id);
    (void)memcpy(item->data, frame.data, CANFD_MAX_DLEN);
    if ((fd == FAKE_SOCKET) && (world->fail.tx == FALSE))
    {
        item->ok = TRUE;
        result = (ssize_t)size;
    }
    else
    {
        item->ok = FALSE;
        result = -1; /* 送れない */
    }
    frame = NoCanFrame;
    return result;
}

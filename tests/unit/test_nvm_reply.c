/* 保存のプロセスの返事を確かめる側の単体テスト（SWR-013・SWR-024）。テストが保存のプロセスの役をする。
 * プロセスを作る所（NvM_Process.c）だけを代役に替え、口（SOCK_SEQPACKET）は本物を使う */
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM.h"
#include "NvM_Message.h"
#include "NvM_Port.h"
#include "NvM_Process.h"
#include "Std_Types.h"
#include "count.h"
#include "save_request.h"
#include "unity.h"

#define BLOCK (REQUEST_BLOCK)
#define OTHER_BLOCK (8U)
#define BLOCKS (2U)
#define OLD (5U)
#define NEW (0x1122334455667788U)
#define NEWER (0x1122334455667789U)
#define FOLDER_LENGTH (32U)
#define ROOM (32U)
#define SHORTEST (1U)
#define BAD_LENGTHS (5U)
#define ONE_MS (1000000)
#define TIME_SIZE (sizeof(struct timespec))
#define LONGEST_WAIT (2000U) /* 仕様：1 ms ずつ、約2秒で諦める */
#define MANY_LOOKS (1000U)   /* 1回でも待つ形なら、ここでテストが時間切れになる */

const Bsw_EcuConfig Bsw_Ecu = {.name = "ecu_x", .messageCount = BLOCKS};
const Bsw_MessageConfig Bsw_Messages[] = {{.name = "ONE", .dataId = BLOCK},
                                          {.name = "TWO", .dataId = OTHER_BLOCK}};

static char Folder[FOLDER_LENGTH];
static NvM_Port Workers[BLOCKS]; /* 保存のプロセスの側の口。並びは Bsw_Messages と同じ */
static uint32_t Started;
static uint8_t Interrupted; /* 次の recv を、合図で中断されたことにする */
static uint8_t MayWait;     /* 待つ間の休みを許す */
static uint8_t Answers;     /* 次に休んだときに、正しい返事を入れる */
static uint8_t HasEnded;    /* 保存のプロセスが終わったことにする */
static uint32_t WaitCount;  /* 休んだ回数 */

ssize_t __real_recv(int file, void *data, size_t length, int flags);
ssize_t __wrap_recv(int file, void *data, size_t length, int flags);
int __wrap_nanosleep(const struct timespec *time, struct timespec *rest);

static void Send(uint32_t worker, NvM_SaveReply reply, size_t length);
static void Answer(uint8_t written, uint64_t value);
static void ExpectRequest(uint32_t worker, NvM_SaveRequest expected);
static void ExpectStatus(uint16_t blockId, NvM_Status expected);
static void ExpectRefusedForever(void);
static void Restart(void);
static void SWR024_waits_for_reply_without_blocking(void);
static void SWR024_saves_in_background_independently(void);
static void SWR024_waits_in_place_when_asked(void);
static void SWR024_gives_up_waiting_in_place(void);
static void SWR024_stop_reads_last_reply(void);
static void SWR024_stop_gives_up_without_reply(void);
static void SWR024_stop_gives_up_on_stuck_process(void);
static void SWR013_request_bytes(void);
static void SWR013_broken_reply_is_refused(void);
static void SWR013_extra_reply_is_refused(void);
static void SWR013_stopped_worker_is_refused(void);
static void SWR013_partial_save_picks_next_slot(void);

/* ---- 代役 ---- */

uint8_t NvMProcess_Start(uint16_t blockId, NvM_Port *port)
{
    static int ends[PORT_ENDS];

    TEST_ASSERT_NOT_NULL(port);
    TEST_ASSERT_LESS_THAN_UINT32(BLOCKS, Started);
    TEST_ASSERT_EQUAL_UINT16(Bsw_Messages[Started].dataId, blockId);
    TEST_ASSERT_EQUAL_INT(0, socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends));
    port->file = ends[0];
    Workers[Started].file = ends[1];
    Count_Up(&Started);
    return TRUE;
}

uint8_t NvMProcess_HaveEnded(void)
{
    return HasEnded;
}

ssize_t __wrap_recv(int file, void *data, size_t length, int flags)
{
    ssize_t result;
    uint32_t noWait;

    TEST_ASSERT_NOT_NULL(data);
    noWait = (uint32_t)flags & (uint32_t)MSG_DONTWAIT;
    TEST_ASSERT_NOT_EQUAL_MESSAGE(0U, noWait, "返事を待つ形で読むと、返事が来ないとき、永遠に止まる");
    if (Interrupted == TRUE)
    {
        Interrupted = FALSE;
        errno = EINTR;
        result = -1;
    }
    else
    {
        result = __real_recv(file, data, length, flags);
    }
    return result;
}

/* 待つ間の休み。本当には休まない */
int __wrap_nanosleep(const struct timespec *time, struct timespec *rest)
{
    static struct timespec asked;
    int result;

    TEST_ASSERT_TRUE_MESSAGE(MayWait, "待つと、周期が止まる");
    TEST_ASSERT_NOT_NULL(time);
    TEST_ASSERT_NULL(rest);
    (void)memcpy(&asked, time, TIME_SIZE);
    TEST_ASSERT_EQUAL_INT64(0, asked.tv_sec);
    TEST_ASSERT_EQUAL_INT64(ONE_MS, asked.tv_nsec);
    Count_Up(&WaitCount);
    if (Answers == TRUE)
    {
        Answers = FALSE;
        Answer(1U, NEW);
    }
    else
    {
        /* 返事を入れない */
    }
    result = 0;
    return result;
}

/* ---- 道具 ---- */

void setUp(void)
{
    static uint64_t value;
    uint32_t i;

    Started = 0U;
    Interrupted = FALSE;
    MayWait = FALSE;
    Answers = FALSE;
    HasEnded = TRUE;
    WaitCount = 0U;
    for (i = 0U; i < BLOCKS; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_WriteCounter(Bsw_Messages[i].dataId, OLD));
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start(FALSE));
    for (i = 0U; i < BLOCKS; i++)
    {
        /* 2つの欄が同じ値なら、1つ目（0）を新しいとみなすので、次に書くのは 1 */
        TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_ReadCounter(Bsw_Messages[i].dataId, &value));
        TEST_ASSERT_EQUAL_UINT64(OLD, value);
    }
}

void tearDown(void)
{
    uint32_t i;

    for (i = 0U; i < BLOCKS; i++)
    {
        (void)close(Workers[i].file); /* もう閉じていることもある */
    }
    MayWait = TRUE;
    Answers = FALSE; /* 相手はもういない */
    HasEnded = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Stop());
}

static void Restart(void)
{
    tearDown();
    setUp();
}

/* reply のバイトの後ろに 0 を足した並びの、先頭から length バイトを送る */
static void Send(uint32_t worker, NvM_SaveReply reply, size_t length)
{
    static uint8_t bytes[ROOM];

    NvMMessage_PackReply(bytes, reply);
    TEST_ASSERT_EQUAL_INT64(length, send(Workers[worker].file, bytes, length, 0));
}

static void Answer(uint8_t written, uint64_t value)
{
    NvM_SaveReply reply;

    reply = Reply_Make(BLOCK, written, value);
    Send(0U, reply, NVM_REPLY_LENGTH);
}

static void ExpectRequest(uint32_t worker, NvM_SaveRequest expected)
{
    static uint8_t bytes[ROOM];
    static NvM_SaveRequest request;
    ssize_t size;
    uint8_t ok;

    size = __real_recv(Workers[worker].file, bytes, ROOM, MSG_DONTWAIT);
    TEST_ASSERT_EQUAL_INT64(NVM_REQUEST_LENGTH, size);
    ok = NvMMessage_UnpackRequest(&request, bytes, (size_t)size);
    TEST_ASSERT_TRUE(ok);
    Request_ExpectSame(expected, request);
}

static void ExpectStatus(uint16_t blockId, NvM_Status expected)
{
    NvM_Status status;

    status = NvM_GetStatus(blockId);
    TEST_ASSERT_EQUAL_INT(expected, status);
}

/* そのプロセスを二度と使わない。正しい返事があとから来ても、次を頼んでも同じ。別のメッセージは通る */
static void ExpectRefusedForever(void)
{
    static NvM_SaveReply reply;
    NvM_SaveRequest request;
    static uint8_t bytes[ROOM];

    ExpectStatus(BLOCK, NVM_FAILED);
    /* 遅れた返事を送る前にも頼む。あとだけだと、余分な返事として断られ、ほかの守りの抜けが分からない */
    NvM_RequestCounter(BLOCK, NEWER, FALSE);
    ExpectStatus(BLOCK, NVM_FAILED);
    reply = Reply_Make(BLOCK, 1U, NEW);
    NvMMessage_PackReply(bytes, reply);
    (void)send(Workers[0].file, bytes, NVM_REPLY_LENGTH, MSG_NOSIGNAL); /* もう読まれない。送れなくてもよい */
    ExpectStatus(BLOCK, NVM_FAILED);
    NvM_RequestCounter(BLOCK, NEWER, FALSE);
    ExpectStatus(BLOCK, NVM_FAILED);
    NvM_RequestCounter(OTHER_BLOCK, NEW, FALSE);
    request = Request_Make(1U, 1U, NEW);
    request.blockId = OTHER_BLOCK;
    ExpectRequest(1U, request);
    reply = Reply_Make(OTHER_BLOCK, 1U, NEW);
    Send(1U, reply, NVM_REPLY_LENGTH);
    ExpectStatus(OTHER_BLOCK, NVM_DONE);
}

/* ---- 待たない（SWR-024） ---- */

static void SWR024_waits_for_reply_without_blocking(void)
{
    uint32_t i;

    NvM_RequestCounter(BLOCK, NEW, FALSE);
    for (i = 0U; i < MANY_LOOKS; i++)
    {
        ExpectStatus(BLOCK, NVM_BUSY);
    }
    Interrupted = TRUE;
    ExpectStatus(BLOCK, NVM_BUSY);
    Answer(1U, NEW);
    ExpectStatus(BLOCK, NVM_DONE);
    ExpectStatus(BLOCK, NVM_DONE); /* もう一度見ても、変わらない */
}

static void SWR024_saves_in_background_independently(void)
{
    static NvM_SaveReply other;
    NvM_SaveRequest request;

    NvM_RequestCounter(BLOCK, NEW, TRUE);
    NvM_RequestCounter(BLOCK, NEWER, TRUE); /* 途中の保存の値を変えない */
    NvM_RequestCounter(OTHER_BLOCK, NEWER, FALSE);
    request = Request_Make(1U, BOTH_SLOTS, NEW);
    ExpectRequest(0U, request);
    TEST_ASSERT_EQUAL_INT64(-1,
                            __real_recv(Workers[0].file, &other, 1U, MSG_DONTWAIT)); /* 2つ目は頼んでいない */
    other = Reply_Make(OTHER_BLOCK, 1U, NEWER);
    Send(1U, other, NVM_REPLY_LENGTH);
    ExpectStatus(OTHER_BLOCK, NVM_DONE);
    ExpectStatus(BLOCK, NVM_BUSY);
    Answer(BOTH_SLOTS, NEW);
    ExpectStatus(BLOCK, NVM_DONE);
}

/* 手で時計を進めるときは、頼んだ所で返事を待つ。返事は、休んだ所で __wrap_nanosleep が入れる */
static void SWR024_waits_in_place_when_asked(void)
{
    tearDown();
    Started = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start(TRUE));
    MayWait = TRUE;
    Answers = TRUE;
    WaitCount = 0U;
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    TEST_ASSERT_EQUAL_UINT32(1U, WaitCount);
    ExpectStatus(BLOCK, NVM_DONE);
    TEST_ASSERT_EQUAL_UINT32(1U, WaitCount);
}

/* 頼んだ所で待つときも、返事が来なければ諦める。結果はまだ分からないので「保存中」。遅れて来れば、受け取る */
static void SWR024_gives_up_waiting_in_place(void)
{
    tearDown();
    Started = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start(TRUE));
    MayWait = TRUE;
    WaitCount = 0U;
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    TEST_ASSERT_EQUAL_UINT32(LONGEST_WAIT, WaitCount);
    ExpectStatus(BLOCK, NVM_BUSY);
    Answer(1U, NEW);
    ExpectStatus(BLOCK, NVM_DONE);
}

/* 終わるときは、頼んだ保存の返事を読んでから止まる */
static void SWR024_stop_reads_last_reply(void)
{
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    MayWait = TRUE;
    Answers = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Stop()); /* 返事は、待ち始めた所で届く */
    TEST_ASSERT_EQUAL_UINT32(1U, WaitCount);
    ExpectStatus(BLOCK, NVM_DONE);
    NvM_RequestCounter(BLOCK, NEWER, FALSE); /* 止まったあとは、頼めない */
    ExpectStatus(BLOCK, NVM_DONE);
}

/* 返事が来なければ、諦めて失敗にする。ほかのメッセージの、届いた返事は読む */
static void SWR024_stop_gives_up_without_reply(void)
{
    static NvM_SaveReply other;

    NvM_RequestCounter(BLOCK, NEW, FALSE);
    NvM_RequestCounter(OTHER_BLOCK, NEW, FALSE);
    other = Reply_Make(OTHER_BLOCK, 1U, NEW);
    Send(1U, other, NVM_REPLY_LENGTH);
    MayWait = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_Stop());
    TEST_ASSERT_EQUAL_UINT32(LONGEST_WAIT, WaitCount);
    ExpectStatus(BLOCK, NVM_FAILED);
    ExpectStatus(OTHER_BLOCK, NVM_DONE);
}

/* 返事が全部来ても、プロセスが終わらなければ、諦めて失敗を返す */
static void SWR024_stop_gives_up_on_stuck_process(void)
{
    HasEnded = FALSE;
    MayWait = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_Stop());
    TEST_ASSERT_EQUAL_UINT32(LONGEST_WAIT, WaitCount);
}

/* ---- 頼みごと ---- */

static void SWR013_request_bytes(void)
{
    static const uint8_t expected[NVM_REQUEST_LENGTH] = {0x07U, 0x00U, 0x01U, 0x02U, 0x88U, 0x77U,
                                                         0x66U, 0x55U, 0x44U, 0x33U, 0x22U, 0x11U};
    static uint8_t bytes[ROOM];

    NvM_RequestCounter(BLOCK, NEW, TRUE);
    TEST_ASSERT_EQUAL_INT64(NVM_REQUEST_LENGTH, __real_recv(Workers[0].file, bytes, ROOM, MSG_DONTWAIT));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, bytes, NVM_REQUEST_LENGTH);
}

/* ---- 壊れた返事（SWR-013） ---- */

static void SWR013_broken_reply_is_refused(void)
{
    static const size_t lengths[BAD_LENGTHS] = {0U, SHORTEST, NVM_REPLY_LENGTH - 1U, NVM_REPLY_LENGTH + 1U,
                                                ROOM};
    static NvM_SaveReply reply;
    uint32_t i;

    for (i = 0U; i < BAD_LENGTHS; i++)
    {
        /* 欠けた所が、前に受けた正しい返事と同じになるように、先に1回通す */
        NvM_RequestCounter(BLOCK, NEW, FALSE);
        Answer(1U, NEW);
        ExpectStatus(BLOCK, NVM_DONE);
        NvM_RequestCounter(BLOCK, NEW, FALSE);
        reply = Reply_Make(BLOCK, 1U, NEW);
        Send(0U, reply, lengths[i]);
        ExpectRefusedForever();
        Restart();
    }
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    reply = Reply_Make(BLOCK, 1U, NEW);
    reply.blockId = OTHER_BLOCK;
    Send(0U, reply, NVM_REPLY_LENGTH);
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    Answer(1U, NEWER);
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    Answer(BOTH_SLOTS, NEW); /* 1つの欄しか頼んでいない */
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    Answer(1U, NEW);
    ExpectStatus(BLOCK, NVM_DONE);
}

/* 頼む前に届いていた返事を、次の頼みごとの返事と取り違えない */
static void SWR013_extra_reply_is_refused(void)
{
    Answer(1U, NEW);
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    Answer(1U, NEW);
    ExpectStatus(BLOCK, NVM_DONE);
}

static void SWR013_stopped_worker_is_refused(void)
{
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    (void)close(Workers[0].file); /* 閉じられなければ、次の確かめが落ちる */
    ExpectStatus(BLOCK, NVM_FAILED);
    (void)signal(SIGPIPE, SIG_DFL); /* 送れないときの合図で、ECU が止まらない */
    NvM_RequestCounter(BLOCK, NEWER, FALSE);
    ExpectStatus(BLOCK, NVM_FAILED);
    Restart();
    (void)close(Workers[0].file); /* 頼む前に終わっていた */
    NvM_RequestCounter(BLOCK, NEW, FALSE);
    ExpectStatus(BLOCK, NVM_FAILED);
}

/* 書けた欄の数で、次に書く欄を選ぶ。確かな欄には書かない */
static void SWR013_partial_save_picks_next_slot(void)
{
    NvM_SaveRequest request;

    NvM_RequestCounter(BLOCK, NEW, TRUE);
    request = Request_Make(1U, BOTH_SLOTS, NEW);
    ExpectRequest(0U, request);
    Answer(0U, NEW);
    ExpectStatus(BLOCK, NVM_FAILED);
    NvM_RequestCounter(BLOCK, NEW, TRUE); /* 同じ欄から書き直す */
    request = Request_Make(1U, BOTH_SLOTS, NEW);
    ExpectRequest(0U, request);
    Answer(1U, NEW);
    ExpectStatus(BLOCK, NVM_FAILED);
    NvM_RequestCounter(BLOCK, NEWER, FALSE); /* 1 には書けたので、残りの欄 */
    request = Request_Make(0U, 1U, NEWER);
    ExpectRequest(0U, request);
    Answer(1U, NEWER);
    ExpectStatus(BLOCK, NVM_DONE);
    NvM_RequestCounter(BLOCK, NEW, TRUE);
    request = Request_Make(1U, BOTH_SLOTS, NEW);
    ExpectRequest(0U, request);
    Answer(BOTH_SLOTS, NEW);
    ExpectStatus(BLOCK, NVM_DONE);
    NvM_RequestCounter(BLOCK, NEW, FALSE); /* 両方に書けたら、同じ欄から */
    request = Request_Make(1U, 1U, NEW);
    ExpectRequest(0U, request);
}

int main(void)
{
    const char *made;
    int failed;

    (void)snprintf(Folder, FOLDER_LENGTH, "/tmp/reply_XXXXXX"); /* 決まった、短い文 */
    made = mkdtemp(Folder);
    failed = EXIT_FAILURE;
    if (made != NULL)
    {
        /* 失敗すると、setUp の保存が失敗して、テストが落ちる */
        (void)setenv("VECU_NVM_DIR", Folder, 1);
        UNITY_BEGIN();
        RUN_TEST(SWR024_waits_for_reply_without_blocking);
        RUN_TEST(SWR024_saves_in_background_independently);
        RUN_TEST(SWR024_waits_in_place_when_asked);
        RUN_TEST(SWR024_gives_up_waiting_in_place);
        RUN_TEST(SWR024_stop_reads_last_reply);
        RUN_TEST(SWR024_stop_gives_up_without_reply);
        RUN_TEST(SWR024_stop_gives_up_on_stuck_process);
        RUN_TEST(SWR013_request_bytes);
        RUN_TEST(SWR013_broken_reply_is_refused);
        RUN_TEST(SWR013_extra_reply_is_refused);
        RUN_TEST(SWR013_stopped_worker_is_refused);
        RUN_TEST(SWR013_partial_save_picks_next_slot);
        failed = UNITY_END();
    }
    else
    {
        (void)fputs("仮のフォルダを作れない\n", stderr); /* 書けなくても、終了コードで分かる */
    }
    return failed;
}

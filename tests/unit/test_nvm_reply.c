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
#include "Std_Types.h"
#include "count.h"
#include "reply_bench.h"
#include "save_request.h"
#include "unity.h"

#define OTHER_BLOCK (8U)
#define OLD (5U)
#define NEW (0x1122334455667788U)
#define NEWER (0x1122334455667789U)
#define FOLDER_LENGTH (32U)
#define ROOM (32U)
#define SHORTEST (1U)
#define BAD_LENGTHS (5U)
#define ONE_MS (1000000)
#define LONGEST_WAIT (2000U) /* 仕様：1 ms ずつ、約2秒で諦める */
#define MANY_LOOKS (1000U)   /* 1回でも待つ形なら、ここでテストが時間切れになる */
#define ONE_SLOT (1U)
#define NO_SLOTS (0U)
#define SLOT_0 (0U)
#define SLOT_1 (1U)
#define ONE_BYTE (1U)
#define FOLDER_FORM ("/tmp/reply_XXXXXX")
#define ENV_FOLDER ("VECU_NVM_DIR")
#define OVERWRITE (1)
#define TEXT_NO_FOLDER ("仮のフォルダを作れない\n")

ssize_t __real_recv(int file, void *data, size_t length, int flags);
ssize_t __wrap_recv(int file, void *data, size_t length, int flags);
int __wrap_nanosleep(const struct timespec *time, struct timespec *rest);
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

const Bsw_EcuConfig Bsw_Ecu = {.name = "ecu_x", .messageCount = BLOCKS};
const Bsw_MessageConfig Bsw_Messages[] = {{.name = "ONE", .dataId = REQUEST_BLOCK},
                                          {.name = "TWO", .dataId = OTHER_BLOCK}};
static char Folder[FOLDER_LENGTH];
static uint8_t Interrupted; /* 次の recv を、合図で中断されたことにする */
static uint8_t MayWait;     /* 待つ間の休みを許す */
static uint8_t Answers;     /* 次に休んだときに、正しい返事を入れる */
static uint32_t WaitCount;  /* 休んだ回数 */
static const struct timespec NoTime = {.tv_sec = 0};
static const NvM_SaveRequest NoRequest = {.blockId = 0U};
static const NvM_SaveReply NoReply = {.blockId = 0U};

/* ---- 代役 ---- */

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
    size_t size;

    TEST_ASSERT_TRUE_MESSAGE(MayWait, "待つと、周期が止まる");
    TEST_ASSERT_NOT_NULL(time);
    TEST_ASSERT_NULL(rest);
    size = sizeof(asked);
    (void)memcpy(&asked, time, size);
    TEST_ASSERT_EQUAL_INT64(0, asked.tv_sec);
    TEST_ASSERT_EQUAL_INT64(ONE_MS, asked.tv_nsec);
    Count_Up(&WaitCount);
    if (Answers == TRUE)
    {
        Answers = FALSE;
        Answer(ONE_SLOT, NEW);
    }
    else
    {
        /* 返事を入れない */
    }
    result = 0;
    asked = NoTime;
    return result;
}

/* ---- 道具 ---- */

void setUp(void)
{
    static uint64_t value;
    uint32_t i;

    Worker_Forget();
    Interrupted = FALSE;
    MayWait = FALSE;
    Answers = FALSE;
    Worker_SetEnded(TRUE);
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
    value = 0U;
}

void tearDown(void)
{
    uint32_t i;

    for (i = 0U; i < BLOCKS; i++)
    {
        Worker_Close(i); /* もう閉じていることもある */
    }
    MayWait = TRUE;
    Answers = FALSE; /* 相手はもういない */
    Worker_SetEnded(TRUE);
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Stop());
}

static void Restart(void)
{
    tearDown();
    setUp();
}

static void Answer(uint8_t written, uint64_t value)
{
    NvM_SaveReply reply;

    reply = Reply_Make(REQUEST_BLOCK, written, value);
    Worker_Send(WORKER, reply, NVM_REPLY_LENGTH);
}

static void ExpectRequest(uint32_t worker, NvM_SaveRequest expected)
{
    NvM_Port port;
    static uint8_t bytes[ROOM];
    static NvM_SaveRequest request;
    ssize_t size;
    uint8_t ok;

    port = Worker_Port(worker);
    size = __real_recv(port.file, bytes, ROOM, MSG_DONTWAIT);
    TEST_ASSERT_EQUAL_INT64(NVM_REQUEST_LENGTH, size);
    ok = NvMMessage_UnpackRequest(&request, bytes, (size_t)size);
    TEST_ASSERT_TRUE(ok);
    Request_ExpectSame(expected, request);
    explicit_bzero(bytes, ROOM);
    request = NoRequest;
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
    NvM_Port port;
    static NvM_SaveReply reply;
    NvM_SaveRequest request;
    static uint8_t bytes[ROOM];

    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    /* 遅れた返事を送る前にも頼む。あとだけだと、余分な返事として断られ、ほかの守りの抜けが分からない */
    NvM_RequestCounter(REQUEST_BLOCK, NEWER, FALSE);
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    reply = Reply_Make(REQUEST_BLOCK, ONE_SLOT, NEW);
    NvMMessage_PackReply(bytes, reply);
    port = Worker_Port(WORKER);
    (void)send(port.file, bytes, NVM_REPLY_LENGTH, MSG_NOSIGNAL); /* もう読まれない。送れなくてもよい */
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    NvM_RequestCounter(REQUEST_BLOCK, NEWER, FALSE);
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    NvM_RequestCounter(OTHER_BLOCK, NEW, FALSE);
    request = Request_Make(SLOT_1, ONE_SLOT, NEW);
    request.blockId = OTHER_BLOCK;
    ExpectRequest(OTHER_WORKER, request);
    reply = Reply_Make(OTHER_BLOCK, ONE_SLOT, NEW);
    Worker_Send(OTHER_WORKER, reply, NVM_REPLY_LENGTH);
    ExpectStatus(OTHER_BLOCK, NVM_DONE);
    reply = NoReply;
    explicit_bzero(bytes, ROOM);
}

/* ---- 待たない（SWR-024） ---- */

static void SWR024_waits_for_reply_without_blocking(void)
{
    uint32_t i;

    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    for (i = 0U; i < MANY_LOOKS; i++)
    {
        ExpectStatus(REQUEST_BLOCK, NVM_BUSY);
    }
    Interrupted = TRUE;
    ExpectStatus(REQUEST_BLOCK, NVM_BUSY);
    Answer(ONE_SLOT, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE); /* もう一度見ても、変わらない */
}

static void SWR024_saves_in_background_independently(void)
{
    NvM_Port port;
    static NvM_SaveReply other;
    NvM_SaveRequest request;

    NvM_RequestCounter(REQUEST_BLOCK, NEW, TRUE);
    NvM_RequestCounter(REQUEST_BLOCK, NEWER, TRUE); /* 途中の保存の値を変えない */
    NvM_RequestCounter(OTHER_BLOCK, NEWER, FALSE);
    request = Request_Make(SLOT_1, BOTH_SLOTS, NEW);
    ExpectRequest(WORKER, request);
    port = Worker_Port(WORKER);
    TEST_ASSERT_EQUAL_INT64(-1,
                            __real_recv(port.file, &other, ONE_BYTE, MSG_DONTWAIT)); /* 2つ目は頼んでいない */
    other = Reply_Make(OTHER_BLOCK, ONE_SLOT, NEWER);
    Worker_Send(OTHER_WORKER, other, NVM_REPLY_LENGTH);
    ExpectStatus(OTHER_BLOCK, NVM_DONE);
    ExpectStatus(REQUEST_BLOCK, NVM_BUSY);
    Answer(BOTH_SLOTS, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
    other = NoReply;
}

/* 手で時計を進めるときは、頼んだ所で返事を待つ。返事は、休んだ所で __wrap_nanosleep が入れる */
static void SWR024_waits_in_place_when_asked(void)
{
    tearDown();
    Worker_Forget();
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start(TRUE));
    MayWait = TRUE;
    Answers = TRUE;
    WaitCount = 0U;
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    TEST_ASSERT_EQUAL_UINT32(1U, WaitCount);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
    TEST_ASSERT_EQUAL_UINT32(1U, WaitCount);
}

/* 頼んだ所で待つときも、返事が来なければ諦める。結果はまだ分からないので「保存中」。遅れて来れば、受け取る */
static void SWR024_gives_up_waiting_in_place(void)
{
    tearDown();
    Worker_Forget();
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Start(TRUE));
    MayWait = TRUE;
    WaitCount = 0U;
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    TEST_ASSERT_EQUAL_UINT32(LONGEST_WAIT, WaitCount);
    ExpectStatus(REQUEST_BLOCK, NVM_BUSY);
    Answer(ONE_SLOT, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
}

/* 終わるときは、頼んだ保存の返事を読んでから止まる */
static void SWR024_stop_reads_last_reply(void)
{
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    MayWait = TRUE;
    Answers = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_OK, NvM_Stop()); /* 返事は、待ち始めた所で届く */
    TEST_ASSERT_EQUAL_UINT32(1U, WaitCount);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
    NvM_RequestCounter(REQUEST_BLOCK, NEWER, FALSE); /* 止まったあとは、頼めない */
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
}

/* 返事が来なければ、諦めて失敗にする。ほかのメッセージの、届いた返事は読む */
static void SWR024_stop_gives_up_without_reply(void)
{
    static NvM_SaveReply other;

    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    NvM_RequestCounter(OTHER_BLOCK, NEW, FALSE);
    other = Reply_Make(OTHER_BLOCK, ONE_SLOT, NEW);
    Worker_Send(OTHER_WORKER, other, NVM_REPLY_LENGTH);
    MayWait = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_Stop());
    TEST_ASSERT_EQUAL_UINT32(LONGEST_WAIT, WaitCount);
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    ExpectStatus(OTHER_BLOCK, NVM_DONE);
    other = NoReply;
}

/* 返事が全部来ても、プロセスが終わらなければ、諦めて失敗を返す */
static void SWR024_stop_gives_up_on_stuck_process(void)
{
    Worker_SetEnded(FALSE);
    MayWait = TRUE;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, NvM_Stop());
    TEST_ASSERT_EQUAL_UINT32(LONGEST_WAIT, WaitCount);
}

/* ---- 頼みごと ---- */

static void SWR013_request_bytes(void)
{
    NvM_Port port;

    static const uint8_t expected[NVM_REQUEST_LENGTH] = {0x07U, 0x00U, 0x01U, 0x02U, 0x88U, 0x77U,
                                                         0x66U, 0x55U, 0x44U, 0x33U, 0x22U, 0x11U};
    static uint8_t bytes[ROOM];

    NvM_RequestCounter(REQUEST_BLOCK, NEW, TRUE);
    port = Worker_Port(WORKER);
    TEST_ASSERT_EQUAL_INT64(NVM_REQUEST_LENGTH, __real_recv(port.file, bytes, ROOM, MSG_DONTWAIT));
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, bytes, NVM_REQUEST_LENGTH);
    explicit_bzero(bytes, ROOM);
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
        NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
        Answer(ONE_SLOT, NEW);
        ExpectStatus(REQUEST_BLOCK, NVM_DONE);
        NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
        reply = Reply_Make(REQUEST_BLOCK, ONE_SLOT, NEW);
        Worker_Send(WORKER, reply, lengths[i]);
        ExpectRefusedForever();
        Restart();
    }
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    reply = Reply_Make(REQUEST_BLOCK, ONE_SLOT, NEW);
    reply.blockId = OTHER_BLOCK;
    Worker_Send(WORKER, reply, NVM_REPLY_LENGTH);
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    Answer(ONE_SLOT, NEWER);
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    Answer(BOTH_SLOTS, NEW); /* 1つの欄しか頼んでいない */
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    Answer(ONE_SLOT, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
    reply = NoReply;
}

/* 頼む前に届いていた返事を、次の頼みごとの返事と取り違えない */
static void SWR013_extra_reply_is_refused(void)
{
    Answer(ONE_SLOT, NEW);
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    ExpectRefusedForever();
    Restart();
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    Answer(ONE_SLOT, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
}

static void SWR013_stopped_worker_is_refused(void)
{
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    Worker_Close(WORKER); /* 閉じられなければ、次の確かめが落ちる */
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    (void)signal(SIGPIPE, SIG_DFL); /* 送れないときの合図で、ECU が止まらない */
    NvM_RequestCounter(REQUEST_BLOCK, NEWER, FALSE);
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    Restart();
    Worker_Close(WORKER); /* 頼む前に終わっていた */
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE);
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
}

/* 書けた欄の数で、次に書く欄を選ぶ。確かな欄には書かない */
static void SWR013_partial_save_picks_next_slot(void)
{
    NvM_SaveRequest request;

    NvM_RequestCounter(REQUEST_BLOCK, NEW, TRUE);
    request = Request_Make(SLOT_1, BOTH_SLOTS, NEW);
    ExpectRequest(WORKER, request);
    Answer(NO_SLOTS, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    NvM_RequestCounter(REQUEST_BLOCK, NEW, TRUE); /* 同じ欄から書き直す */
    request = Request_Make(SLOT_1, BOTH_SLOTS, NEW);
    ExpectRequest(WORKER, request);
    Answer(ONE_SLOT, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_FAILED);
    NvM_RequestCounter(REQUEST_BLOCK, NEWER, FALSE); /* 1 には書けたので、残りの欄 */
    request = Request_Make(SLOT_0, ONE_SLOT, NEWER);
    ExpectRequest(WORKER, request);
    Answer(ONE_SLOT, NEWER);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
    NvM_RequestCounter(REQUEST_BLOCK, NEW, TRUE);
    request = Request_Make(SLOT_1, BOTH_SLOTS, NEW);
    ExpectRequest(WORKER, request);
    Answer(BOTH_SLOTS, NEW);
    ExpectStatus(REQUEST_BLOCK, NVM_DONE);
    NvM_RequestCounter(REQUEST_BLOCK, NEW, FALSE); /* 両方に書けたら、同じ欄から */
    request = Request_Make(SLOT_1, ONE_SLOT, NEW);
    ExpectRequest(WORKER, request);
}

int main(void)
{
    const char *made;
    int failed;

    (void)snprintf(Folder, FOLDER_LENGTH, FOLDER_FORM); /* 決まった、短い文 */
    made = mkdtemp(Folder);
    failed = EXIT_FAILURE;
    if (made != NULL)
    {
        /* 失敗すると、setUp の保存が失敗して、テストが落ちる */
        (void)setenv(ENV_FOLDER, Folder, OVERWRITE);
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
        (void)fputs(TEXT_NO_FOLDER, stderr); /* 書けなくても、終了コードで分かる */
    }
    return failed;
}

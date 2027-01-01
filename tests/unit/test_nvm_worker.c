/* 保存のプロセスの本体の単体テスト（SWR-013・SWR-024）。テストが ECU の役をする。
 * 頼みごとを先に口へ入れ、頼む向きを閉じてから本体を呼ぶので、1つの流れで動く */
#include <fcntl.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "Bsw_Cfg.h"
#include "NvM.h"
#include "NvM_Message.h"
#include "NvM_Port.h"
#include "NvM_Worker.h"
#include "Std_Types.h"
#include "count.h"
#include "save_request.h"
#include "unity.h"

#define RECORD_NUMBERS (2U) /* 値と、反転した値 */
#define SECOND_SLOT (2U)    /* 2つ目の欄を書くとき（書き込みを数えて、2回目） */
#define OUTSIDE_SLOT (2U)   /* 欄の番号は 0 と 1。その外 */
#define BLOCK (REQUEST_BLOCK)
#define OTHER_BLOCK (8U)
#define OLD (5U)
#define NEW (9U)
#define NEWER (10U)
#define RECORD_LENGTH (16U) /* 値と、その反転 */
#define SECOND_AT (4096)
#define FOLDER_LENGTH (32U)
#define PATH_LENGTH (64U)
#define NEVER (99U)
#define ROOM (32U)
#define LOG_LENGTH (64U)
#define BAD_LENGTHS (4U)

const Bsw_EcuConfig Bsw_Ecu = {.name = "ecu_x"};

static char Folder[FOLDER_LENGTH];
static char Path[PATH_LENGTH];
static char Log[LOG_LENGTH]; /* 確定（f）と返事（r）の順 */
static uint32_t Syncs;
static uint32_t FailSyncAt;
static int Ends[PORT_ENDS]; /* 0 が ECU の側、1 が保存のプロセスの側 */

int __wrap_fsync(int file);
ssize_t __real_send(int file, const void *data, size_t length, int flags);
ssize_t __wrap_send(int file, const void *data, size_t length, int flags);

static void Note(const char *mark);
static void Ask(NvM_SaveRequest request);
static void Serve(void);
static void ExpectReply(uint8_t written, uint64_t value);
static void ExpectEnd(void);
static uint64_t SlotValue(off_t at);
static void SWR013_replies_after_sync(void);
static void SWR013_reports_written_slots(void);
static void SWR013_broken_request_writes_nothing(void);
static void SWR024_finishes_pending_save_before_exit(void);
static void SWR024_ends_without_reader(void);

static void Note(const char *mark)
{
    size_t used;

    TEST_ASSERT_NOT_NULL(mark);
    used = strlen(Log);
    TEST_ASSERT_LESS_THAN_size_t(LOG_LENGTH - 1U, used);
    Log[used] = mark[0];
    Log[used + 1U] = '\0';
}

int __wrap_fsync(int file)
{
    int result;

    (void)file;
    Count_Up(&Syncs);
    Note("f");
    result = 0;
    if (Syncs == FailSyncAt)
    {
        result = -1;
    }
    else
    {
        /* 成功 */
    }
    return result;
}

ssize_t __wrap_send(int file, const void *data, size_t length, int flags)
{
    ssize_t result;

    TEST_ASSERT_NOT_NULL(data);
    if (file == Ends[1])
    {
        Note("r");
    }
    else
    {
        /* テストが送る頼みごと */
    }
    result = __real_send(file, data, length, flags);
    return result;
}

void setUp(void)
{
    Std_ReturnType written;

    FailSyncAt = NEVER;
    written = NvM_WriteCounter(BLOCK, OLD);
    TEST_ASSERT_EQUAL_UINT8(E_OK, written);
    TEST_ASSERT_EQUAL_INT(0, socketpair(AF_UNIX, SOCK_SEQPACKET, 0, Ends));
    Syncs = 0U;
    Log[0] = '\0';
}

void tearDown(void)
{
    (void)close(Ends[0]); /* もう閉じていることもある */
    (void)close(Ends[1]);
}

static void Ask(NvM_SaveRequest request)
{
    static uint8_t bytes[NVM_REQUEST_LENGTH];
    ssize_t sent;

    NvMMessage_PackRequest(bytes, request);
    sent = send(Ends[0], bytes, NVM_REQUEST_LENGTH, 0);
    TEST_ASSERT_EQUAL_INT64(NVM_REQUEST_LENGTH, sent);
}

/* 頼み終わり、本体が自分で終わるまで動かす。終わらなければ、テストが時間切れで落ちる */
static void Serve(void)
{
    static NvM_Port port;

    TEST_ASSERT_EQUAL_INT(0, shutdown(Ends[0], SHUT_WR));
    port.file = Ends[1];
    NvMWorker_Serve(port, BLOCK);
    (void)close(port.file); /* 本物では、プロセスが終わって閉じる */
}

static void ExpectReply(uint8_t written, uint64_t value)
{
    static uint8_t bytes[ROOM];
    static NvM_SaveReply reply;
    ssize_t size;
    uint8_t ok;

    size = recv(Ends[0], bytes, ROOM, MSG_DONTWAIT);
    TEST_ASSERT_EQUAL_INT64(NVM_REPLY_LENGTH, size);
    ok = NvMMessage_UnpackReply(&reply, bytes, (size_t)size);
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_EQUAL_UINT16(BLOCK, reply.blockId);
    TEST_ASSERT_EQUAL_UINT8(written, reply.written);
    TEST_ASSERT_EQUAL_UINT64(value, reply.value);
}

static void ExpectEnd(void)
{
    static uint8_t bytes[ROOM];

    TEST_ASSERT_EQUAL_INT64(0, recv(Ends[0], bytes, ROOM, MSG_DONTWAIT));
}

static uint64_t SlotValue(off_t at)
{
    static uint64_t record[RECORD_NUMBERS];
    ssize_t size;
    int file;

    file = open(Path, O_RDONLY);
    size = pread(file, record, RECORD_LENGTH, at);
    (void)close(file); /* 読むだけ */
    TEST_ASSERT_EQUAL_INT64(RECORD_LENGTH, size);
    TEST_ASSERT_EQUAL_UINT64(~record[1], record[0]);
    return record[0];
}

static void SWR013_replies_after_sync(void)
{
    NvM_SaveRequest request;

    request = Request_Make(1U, 1U, NEW);
    Ask(request);
    Serve();
    TEST_ASSERT_EQUAL_STRING("fr", Log);
    ExpectReply(1U, NEW);
    ExpectEnd();
    TEST_ASSERT_EQUAL_UINT64(OLD, SlotValue(0));
    TEST_ASSERT_EQUAL_UINT64(NEW, SlotValue(SECOND_AT));
}

/* 頼む側は、書けた欄の数で、次に書く欄を決める */
static void SWR013_reports_written_slots(void)
{
    NvM_SaveRequest request;

    FailSyncAt = 1U;
    request = Request_Make(1U, BOTH_SLOTS, NEW);
    Ask(request); /* 1つ目に失敗したら、確かな欄（0）に触らない */
    request = Request_Make(1U, BOTH_SLOTS, NEWER);
    Ask(request);
    Serve();
    TEST_ASSERT_EQUAL_STRING("frffr", Log);
    ExpectReply(0U, NEW);
    ExpectReply(BOTH_SLOTS, NEWER);
    ExpectEnd();
    TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(0));
    TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(SECOND_AT));
    tearDown();
    setUp();
    FailSyncAt = SECOND_SLOT;
    request = Request_Make(0U, BOTH_SLOTS, NEW);
    Ask(request);
    Serve();
    ExpectReply(1U, NEW);
    TEST_ASSERT_EQUAL_UINT64(NEW, SlotValue(0));
}

static void SWR024_finishes_pending_save_before_exit(void)
{
    NvM_SaveRequest request;

    request = Request_Make(0U, 1U, NEW);
    Ask(request);
    request = Request_Make(1U, 1U, NEWER);
    Ask(request);
    Serve();
    ExpectReply(1U, NEW);
    ExpectReply(1U, NEWER);
    ExpectEnd();
    TEST_ASSERT_EQUAL_UINT64(NEW, SlotValue(0));
    TEST_ASSERT_EQUAL_UINT64(NEWER, SlotValue(SECOND_AT));
}

static void SWR013_broken_request_writes_nothing(void)
{
    static const size_t lengths[BAD_LENGTHS] = {1U, NVM_REQUEST_LENGTH - 1U, NVM_REQUEST_LENGTH + 1U, ROOM};
    static uint8_t bytes[ROOM];
    NvM_SaveRequest request;
    uint32_t i;

    for (i = 0U; i < BAD_LENGTHS; i++)
    {
        request = Request_Make(0U, 1U, NEW);
        NvMMessage_PackRequest(bytes, request);
        TEST_ASSERT_EQUAL_INT64(lengths[i], send(Ends[0], bytes, lengths[i], 0));
        Ask(request); /* 壊れた相手の、そのあとの頼みごとも聞かない */
        Serve();
        TEST_ASSERT_EQUAL_STRING("", Log);
        TEST_ASSERT_EQUAL_UINT64(OLD, SlotValue(0));
        tearDown();
        setUp();
    }
    request = Request_Make(OUTSIDE_SLOT, 1U, NEW);
    Ask(request); /* 3つ目の欄はない */
    Serve();
    TEST_ASSERT_EQUAL_STRING("", Log);
    tearDown();
    setUp();
    request = Request_Make(0U, 1U, NEW);
    request.blockId = OTHER_BLOCK;
    Ask(request); /* 担当の違う番号 */
    Serve();
    TEST_ASSERT_EQUAL_STRING("", Log);
    tearDown();
    setUp();
    request = Request_Make(0U, 1U, NEW);
    Ask(request);
    Serve();
    ExpectReply(1U, NEW);
    TEST_ASSERT_EQUAL_UINT64(NEW, SlotValue(0));
}

/* ECU が急に止まった。頼まれた分は終え、返せなくても、自分も止まらずに終わる */
static void SWR024_ends_without_reader(void)
{
    static NvM_Port port;
    NvM_SaveRequest request;

    request = Request_Make(0U, 1U, NEW);
    Ask(request);
    (void)close(Ends[0]); /* 閉じられなければ、本体が終わらず、時間切れで落ちる */
    port.file = Ends[1];
    NvMWorker_Serve(port, BLOCK);
    TEST_ASSERT_EQUAL_UINT64(NEW, SlotValue(0));
}

int main(void)
{
    const char *made;
    int failed;

    (void)signal(SIGPIPE, SIG_DFL); /* 送れないときの合図で止まらないことを、本体に求める */
    (void)snprintf(Folder, FOLDER_LENGTH, "/tmp/worker_XXXXXX");
    made = mkdtemp(Folder);
    /* 途中で切れると、SlotValue が開けずに、テストが落ちる */
    (void)snprintf(Path, PATH_LENGTH, "%s/counter_ecu_x_%u.bin", Folder, BLOCK);
    failed = EXIT_FAILURE;
    if (made != NULL)
    {
        /* 失敗すると、setUp の保存が失敗して、テストが落ちる */
        (void)setenv("VECU_NVM_DIR", Folder, 1);
        UNITY_BEGIN();
        RUN_TEST(SWR013_replies_after_sync);
        RUN_TEST(SWR013_reports_written_slots);
        RUN_TEST(SWR013_broken_request_writes_nothing);
        RUN_TEST(SWR024_finishes_pending_save_before_exit);
        RUN_TEST(SWR024_ends_without_reader);
        failed = UNITY_END();
    }
    else
    {
        (void)fputs("仮のフォルダを作れない\n", stderr); /* 書けなくても、終了コードで分かる */
    }
    return failed;
}

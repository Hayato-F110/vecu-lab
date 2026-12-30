/* held_bench.h の中身 */
#include "held_bench.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "BswM.h"
#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "KeyM.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "count.h"
#include "frame.h"
#include "held_config.h"
#include "unity.h"

#define KEYS (4U)
#define FIRST_FILL (0x10U) /* 0番の鍵の、どのバイトも同じ値 */
#define SMALL_FRAME (32U)
#define COUNTER_LENGTH (8U)
#define BITS_PER_BYTE (8U)
#define FIRST_TICK (100U)
#define TEXT_LENGTH (512U)
#define BLOCKS_SIZE (256U)
#define SENT_COUNT_SIZE (32U)

/* 不揮発メモリーの、1つのメッセージの分 */
typedef struct
{
    uint64_t requested;
    uint64_t stored;
    NvM_Status status;
    uint32_t requests;
    uint8_t exists;
    uint8_t both;
} Block;

static void Append(char *list, const char *text);
static TestFrame Make(uint8_t index, const uint8_t *key, Frame_Message message);

static uint8_t Keys[KEYS][CSM_KEY_LENGTH]; /* 番号ごとの鍵。解錠用の鍵は、更新で替わる */

static Block Blocks[MESSAGES];
_Static_assert(BLOCKS_SIZE == (sizeof(Blocks)), "BLOCKS_SIZE の値");
static uint8_t WriteFails;
static uint32_t Tick;
static uint8_t Sent[MESSAGES][SMALL_FRAME];
static uint32_t SentCount[MESSAGES];
_Static_assert(SENT_COUNT_SIZE == (sizeof(SentCount)), "SENT_COUNT_SIZE の値");
static char Delivered[TEXT_LENGTH];
static char Events[TEXT_LENGTH];
static uint64_t NextCounter;

/* 起きたことの列（TEXT_LENGTH 文字）の後ろに足す */
static void Append(char *list, const char *text)
{
    size_t used;
    size_t room;
    int written;

    TEST_ASSERT_NOT_NULL(list);
    TEST_ASSERT_NOT_NULL(text);
    used = strlen(list);
    room = TEXT_LENGTH - used;
    written = snprintf(&list[used], room, "%s", text);
    TEST_ASSERT_GREATER_THAN_INT(0, written);
    TEST_ASSERT_LESS_THAN_size_t(room, (size_t)written); /* 入りきらなければ、比べる前に落とす */
}

void Bench_Start(void)
{
    uint32_t i;
    int fill;

    (void)memset(Blocks, 0, BLOCKS_SIZE);
    (void)memset(SentCount, 0, SENT_COUNT_SIZE);
    for (i = 0U; i < KEYS; i++)
    {
        fill = (int)(FIRST_FILL + i);
        (void)memset(Keys[i], fill, CSM_KEY_LENGTH);
    }
    WriteFails = FALSE;
    Tick = FIRST_TICK;
    Delivered[0] = '\0';
    Events[0] = '\0';
    NextCounter = 1U;
    Start();
    BswM_Init();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
}

void Start(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Init());
}

const char *Bench_Delivered(void)
{
    return Delivered;
}

const char *Bench_Events(void)
{
    return Events;
}

void Bench_ClearEvents(void)
{
    Events[0] = '\0';
}

void Bench_ClearDelivered(void)
{
    Delivered[0] = '\0';
}

uint32_t Bench_SentCount(uint8_t index)
{
    return SentCount[index];
}

const uint8_t *Bench_Sent(uint8_t index)
{
    return Sent[index];
}

uint8_t Bench_SentByte(uint8_t index, uint32_t at)
{
    return Sent[index][at];
}

uint64_t Bench_Stored(uint8_t index)
{
    return Blocks[index].stored;
}

uint64_t Bench_Requested(uint8_t index)
{
    return Blocks[index].requested;
}

uint32_t Bench_Requests(uint8_t index)
{
    return Blocks[index].requests;
}

uint8_t Bench_Exists(uint8_t index)
{
    return Blocks[index].exists;
}

uint8_t Bench_IsBoth(uint8_t index)
{
    return Blocks[index].both;
}

uint8_t Bench_IsBusy(uint8_t index)
{
    uint8_t busy;

    if (Blocks[index].status == NVM_BUSY)
    {
        busy = TRUE;
    }
    else
    {
        busy = FALSE;
    }
    return busy;
}

uint8_t Bench_UnlockKey(void)
{
    return Keys[UNLOCK_KEY][0];
}

uint64_t Bench_LastCounter(void)
{
    uint64_t last;

    last = NextCounter - 1U;
    return last;
}

void Bench_SetWriteFails(uint8_t fails)
{
    WriteFails = fails;
}

void Bench_LoseSave(uint8_t index)
{
    Blocks[index].status = NVM_FAILED;
}

void Bench_MoveClock(uint32_t ticks)
{
    Count_Advance(&Tick, ticks);
}

/* ---- 差し替えた部品 ---- */

uint32_t Os_GetTick(void)
{
    return Tick;
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    Std_ReturnType result;
    uint32_t i;
    uint8_t index;
    uint64_t counter;

    TEST_ASSERT_NOT_NULL(data);
    index = Bench_IndexOf(canId);
    counter = 0U;
    TEST_ASSERT_EQUAL_UINT8(SMALL_FRAME, length);
    for (i = 0U; i < COUNTER_LENGTH; i++)
    {
        counter = (counter << BITS_PER_BYTE) | data[i];
    }
    /* どのテストでも、保存し終えた予約の中のカウンターでしか送らない */
    TEST_ASSERT_TRUE(counter <= Blocks[index].stored);
    (void)memcpy(Sent[index], data, SMALL_FRAME);
    Count_Up(&SentCount[index]);
    result = E_OK;
    return result;
}

/* 「分からない」にさせたことは、? で残す */
void Rte_OnMessageLost(uint8_t messageIndex)
{
    TEST_ASSERT_LESS_THAN_UINT8(MESSAGES, messageIndex);
    Append(Delivered, "?");
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;
    static char initial[2]; /* 頭文字と、終わりの文字 */

    TEST_ASSERT_NOT_NULL(payload);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(One, payload, LENGTH);
    initial[0] = Bsw_Messages[messageIndex].name[0];
    Append(Delivered, initial);
    result = E_OK;
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_NOT_NULL(source);
    Append(Events, event);
    Append(Events, ":");
    Append(Events, source);
    Append(Events, " ");
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    Std_ReturnType result;
    uint8_t index;

    TEST_ASSERT_NOT_NULL(value);
    index = Bench_IndexOf(blockId);
    *value = Blocks[index].stored;
    result = E_NO_DATA;
    if (Blocks[index].exists == TRUE)
    {
        result = E_OK;
    }
    else
    {
        /* まだファイルがない */
    }
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    Std_ReturnType result;
    uint8_t index;

    index = Bench_IndexOf(blockId);
    result = E_NOT_OK;
    if (WriteFails == FALSE)
    {
        Blocks[index].stored = value;
        Blocks[index].exists = TRUE;
        result = E_OK;
    }
    else
    {
        /* 保存の失敗。前の値のまま */
    }
    return result;
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, uint8_t both)
{
    uint8_t index;

    index = Bench_IndexOf(blockId);
    TEST_ASSERT_TRUE(Blocks[index].status != NVM_BUSY);
    Blocks[index].status = NVM_BUSY;
    Blocks[index].requested = value;
    Blocks[index].both = both;
    Count_Up(&Blocks[index].requests);
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    NvM_Status result;
    uint8_t index;

    index = Bench_IndexOf(blockId);
    result = Blocks[index].status;
    return result;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(key);
    TEST_ASSERT_LESS_THAN_UINT8(KEYS, keyId);
    (void)memcpy(key, Keys[keyId], CSM_KEY_LENGTH);
    result = E_OK;
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(key);
    TEST_ASSERT_LESS_THAN_UINT8(KEYS, keyId);
    (void)memcpy(Keys[keyId], key, CSM_KEY_LENGTH);
    result = E_OK;
    return result;
}

/* ---- テストの道具 ---- */

void Complete(uint8_t index, uint8_t ok)
{
    TEST_ASSERT_EQUAL_INT(NVM_BUSY, Blocks[index].status);
    if (ok == TRUE)
    {
        Blocks[index].status = NVM_DONE;
        Blocks[index].stored = Blocks[index].requested;
    }
    else
    {
        Blocks[index].status = NVM_FAILED;
    }
}

void NextTick(void)
{
    Bench_MoveClock(1U);
    SecPdu_MainFunction();
}

/* message の、番号と長さは index の設定から、カウンターは次の値を入れる */
static TestFrame Make(uint8_t index, const uint8_t *key, Frame_Message message)
{
    static TestFrame frame;
    Frame_Message next;

    TEST_ASSERT_NOT_NULL(key);
    next = message;
    next.counter = Count_Take(&NextCounter);
    next.id = Bsw_Messages[index].canId;
    next.length = Bsw_Messages[index].payloadLength;
    frame.index = index;
    frame.length = SECPDU_OVERHEAD + next.length;
    Frame_Make(frame.data, key, next);
    return frame;
}

TestFrame Craft(uint8_t index, const uint8_t *payload)
{
    TestFrame frame;
    Frame_Message message;
    uint8_t keyId;

    TEST_ASSERT_NOT_NULL(payload);
    keyId = Bsw_Messages[index].keyId;
    message.payload = payload;
    message.challenge = NULL;
    frame = Make(index, Keys[keyId], message);
    return frame;
}

void Receive(TestFrame frame)
{
    static TestFrame given;
    uint8_t length;

    given = frame;
    length = (uint8_t)given.length;
    SecPdu_RxIndication(Bsw_Messages[given.index].canId, given.data, length);
}

void ReceiveNew(uint8_t index, const uint8_t *payload)
{
    TestFrame frame;

    TEST_ASSERT_NOT_NULL(payload);
    frame = Craft(index, payload);
    Receive(frame);
}

void IssueChallenge(uint8_t *challenge)
{
    uint32_t before;
    Frame_Reading reading;
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(challenge);
    before = SentCount[B_CHALLENGE];
    ReceiveNew(B_START, Zero);
    Complete(B_START, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(before + 1U, SentCount[B_CHALLENGE]);
    reading.payload = challenge;
    reading.id = CHALLENGE_ID;
    reading.length = LENGTH;
    result = Frame_Read(Sent[B_CHALLENGE], Keys[UNLOCK_KEY], reading);
    TEST_ASSERT_EQUAL_UINT8(E_OK, result);
}

void ReceiveAnswer(const uint8_t *challenge)
{
    TestFrame frame;
    Frame_Message message;

    TEST_ASSERT_NOT_NULL(challenge);
    message.payload = One;
    message.challenge = challenge;
    frame = Make(B_CMD, Keys[UNLOCK_KEY], message);
    Receive(frame);
}

void ReceiveCommand(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveAnswer(challenge);
}

TestFrame CraftUpdate(void)
{
    TestFrame result;
    static uint8_t payload[KEYM_UPDATE_LENGTH];

    (void)memset(payload, 0, KEYM_UPDATE_LENGTH);
    payload[0] = UNLOCK_KEY;
    (void)memset(&payload[KEYM_KEY_AT], NEW_FILL, CSM_KEY_LENGTH);
    result = Craft(UPDATE, payload);
    return result;
}

void ReceiveUpdate(void)
{
    TestFrame update;

    update = CraftUpdate();
    Receive(update);
}

void Press(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Transmit(A_CMD, One));
}

void ExpectNewUpdatePasses(void)
{
    ReceiveUpdate();
    Complete(UPDATE, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(NEW_FILL, Keys[UNLOCK_KEY][0]);
}

void AssertStillUnlocks(void)
{
    Bench_ClearDelivered();
    Bench_ClearEvents();
    ReceiveCommand();
    Complete(B_CMD, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Delivered);
    TEST_ASSERT_EQUAL_STRING("", Events);
}

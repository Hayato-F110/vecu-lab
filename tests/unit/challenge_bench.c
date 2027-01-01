/* challenge_bench.h の中身 */
#include "challenge_bench.h"

#include <stddef.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Challenge.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "count.h"
#include "exchange.h"
#include "frame.h"
#include "unity.h"

#define SENT_KINDS (3U)
#define MESSAGES (6U)
#define ONE_TICK (1U)

/* 乱数だけを失敗させる（リンカーの --wrap で差し替える） */
Std_ReturnType __real_Crypto_Random(uint8_t *output, uint32_t length);
Std_ReturnType __wrap_Crypto_Random(uint8_t *output, uint32_t length);

const Bsw_EcuConfig Bsw_Ecu = {
    .name = "test", .tickMs = 10U, .holdLimitTicks = 20U, .answerLimitTicks = 17U, .messageCount = MESSAGES};
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {
    {.name = "A_CMD",
     .canId = CMD_ID,
     .dataId = CMD_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = TRUE,
     .role = BSW_ROLE_COMMAND,
     .commandIndex = 0U,
     .startIndex = 1U,
     .challengeIndex = 2U,
     .timeoutTicks = TIMEOUT},
    {.name = "A_START",
     .canId = START_ID,
     .dataId = START_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = TRUE,
     .role = BSW_ROLE_START,
     .commandIndex = 0U,
     .startIndex = 1U,
     .challengeIndex = 2U,
     .timeoutTicks = TIMEOUT},
    {.name = "A_CHALLENGE",
     .canId = CHALLENGE_ID,
     .dataId = CHALLENGE_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = FALSE,
     .role = BSW_ROLE_CHALLENGE,
     .commandIndex = 0U,
     .startIndex = 1U,
     .challengeIndex = 2U,
     .timeoutTicks = TIMEOUT},
    {.name = "B_CMD",
     .canId = CMD_ID,
     .dataId = CMD_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = FALSE,
     .role = BSW_ROLE_COMMAND,
     .commandIndex = 3U,
     .startIndex = 4U,
     .challengeIndex = 5U,
     .timeoutTicks = TIMEOUT},
    {.name = "B_START",
     .canId = START_ID,
     .dataId = START_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = FALSE,
     .role = BSW_ROLE_START,
     .commandIndex = 3U,
     .startIndex = 4U,
     .challengeIndex = 5U,
     .timeoutTicks = TIMEOUT},
    {.name = "B_CHALLENGE",
     .canId = CHALLENGE_ID,
     .dataId = CHALLENGE_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = TRUE,
     .role = BSW_ROLE_CHALLENGE,
     .commandIndex = 3U,
     .startIndex = 4U,
     .challengeIndex = 5U,
     .timeoutTicks = TIMEOUT},
};

const uint8_t Bench_Unlock[LENGTH] = {1U};
const uint8_t Bench_Zero[LENGTH] = {0U};
static const uint8_t SharedKey[CSM_KEY_LENGTH] = {0x5AU, 0xA5U}; /* どのメッセージも、同じ鍵を使う */

static uint32_t Tick;
static uint8_t Sent[SENT_KINDS][FRAME_LENGTH]; /* CAN ID ごとの、最後に送ったフレーム */
static uint32_t SentCount[SENT_KINDS];
static Std_ReturnType TransmitResult;
static Std_ReturnType WriteResult;
static Std_ReturnType RteResult;
static uint8_t RandomFails;
static uint32_t Deliveries;
static uint32_t Arrivals; /* 「相手は動いている」と知らせた回数 */
static uint32_t Events;
static const char *LastEvent;
static uint64_t NextCounter; /* 試験が作るフレームのカウンター */

void Bench_Start(void)
{
    size_t length;

    Tick = UINT32_MAX - 5U; /* 時計の値が一周するところも、いつも通る */
    length = sizeof(Sent);
    explicit_bzero(Sent, length);
    length = sizeof(SentCount);
    explicit_bzero(SentCount, length);
    TransmitResult = E_OK;
    WriteResult = E_OK;
    RteResult = E_OK;
    RandomFails = FALSE;
    Deliveries = 0U;
    Arrivals = 0U;
    Events = 0U;
    LastEvent = "";
    NextCounter = 1U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Init());
}

void Bench_SetTransmitResult(Std_ReturnType result)
{
    TransmitResult = result;
}

void Bench_SetWriteResult(Std_ReturnType result)
{
    WriteResult = result;
}

void Bench_SetRteResult(Std_ReturnType result)
{
    RteResult = result;
}

void Bench_SetRandomFails(uint8_t fails)
{
    RandomFails = fails;
}

uint32_t Bench_Deliveries(void)
{
    return Deliveries;
}

uint32_t Bench_Arrivals(void)
{
    return Arrivals;
}

uint32_t Bench_Events(void)
{
    return Events;
}

const char *Bench_LastEvent(void)
{
    return LastEvent;
}

void Bench_ClearDeliveries(void)
{
    Deliveries = 0U;
}

uint32_t Bench_SentCount(uint8_t kind)
{
    return SentCount[kind];
}

const uint8_t *Bench_Sent(uint8_t kind)
{
    return Sent[kind];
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
    uint32_t kind;

    TEST_ASSERT_NOT_NULL(data);
    TEST_ASSERT_EQUAL_UINT8(FRAME_LENGTH, length);
    kind = canId - CMD_ID;
    TEST_ASSERT_LESS_THAN_UINT32(SENT_KINDS, kind);
    if (TransmitResult == E_OK)
    {
        (void)memcpy(Sent[kind], data, FRAME_LENGTH);
        Count_Up(&SentCount[kind]);
    }
    else
    {
        /* 送れなかった。最後に送ったフレームは変えない */
    }
    return TransmitResult;
}

void Rte_OnMessageArrived(uint8_t messageIndex)
{
    TEST_ASSERT_EQUAL_UINT8(B_CMD, messageIndex); /* 知らせるのは、SWC が受けるメッセージの番号だけ */
    Count_Up(&Arrivals);
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    TEST_ASSERT_EQUAL_UINT8(B_CMD, messageIndex); /* 開始の合図と問いは、RTE に渡さない */
    TEST_ASSERT_NOT_NULL(payload);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(Bench_Unlock, payload, LENGTH);
    if (RteResult == E_OK)
    {
        Count_Up(&Deliveries);
    }
    else
    {
        /* RTE が断ったので、渡した数に入れない */
    }
    return RteResult;
}

void Dem_Report(const char *event, const char *source)
{
    TEST_ASSERT_NOT_NULL(event);
    (void)source;
    LastEvent = event;
    Count_Up(&Events);
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    Std_ReturnType result;

    (void)blockId;
    TEST_ASSERT_NOT_NULL(value);
    *value = 0U;
    result = E_NO_DATA;
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    (void)blockId;
    (void)value;
    return WriteResult;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result;

    (void)keyId;
    TEST_ASSERT_NOT_NULL(key);
    (void)memcpy(key, SharedKey, CSM_KEY_LENGTH);
    result = E_OK;
    return result;
}

/* 鍵の更新は test_keym.c で見る。ここでは呼ばれない */
Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    Std_ReturnType result;

    (void)keyId;
    (void)key;
    result = E_NOT_OK;
    return result;
}

Std_ReturnType __wrap_Crypto_Random(uint8_t *output, uint32_t length)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(output);
    result = E_NOT_OK;
    if (RandomFails == FALSE)
    {
        result = __real_Crypto_Random(output, length);
    }
    else
    {
        /* 失敗させる。output には何も書かない */
    }
    return result;
}

/* ---- テストの道具 ---- */

void Craft(uint8_t *frame, uint32_t id, const uint8_t *payload)
{
    Frame_Message message;

    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_NOT_NULL(payload);
    message.counter = Count_Take(&NextCounter);
    message.payload = payload;
    message.challenge = NULL;
    message.id = id;
    message.length = LENGTH;
    Frame_Make(frame, SharedKey, message);
}

void CraftCommand(uint8_t *frame, uint64_t counter, const uint8_t *challenge)
{
    Frame_Message message;

    TEST_ASSERT_NOT_NULL(frame);
    TEST_ASSERT_NOT_NULL(challenge);
    message.counter = counter;
    message.payload = Bench_Unlock;
    message.challenge = challenge;
    message.id = CMD_ID;
    message.length = LENGTH;
    Frame_Make(frame, SharedKey, message);
}

void Receive(uint32_t id, const uint8_t *frame)
{
    TEST_ASSERT_NOT_NULL(frame);
    LastEvent = "";
    SecPdu_RxIndication(id, frame, FRAME_LENGTH);
}

void RequestChallenge(uint8_t *challenge)
{
    static uint8_t frame[FRAME_LENGTH];
    Frame_Reading reading;
    Std_ReturnType result;
    uint32_t before;

    TEST_ASSERT_NOT_NULL(challenge);
    before = SentCount[CHALLENGE];
    Craft(frame, START_ID, Bench_Zero);
    Receive(START_ID, frame);
    TEST_ASSERT_EQUAL_UINT32(before + 1U, SentCount[CHALLENGE]);
    reading.payload = challenge;
    reading.id = CHALLENGE_ID;
    reading.length = LENGTH;
    result = Frame_Read(Sent[CHALLENGE], SharedKey, reading);
    TEST_ASSERT_EQUAL_UINT8(E_OK, result);
    explicit_bzero(frame, FRAME_LENGTH);
}

void Command(const uint8_t *challenge)
{
    static uint8_t frame[FRAME_LENGTH];
    uint64_t counter;

    TEST_ASSERT_NOT_NULL(challenge);
    counter = Count_Take(&NextCounter);
    CraftCommand(frame, counter, challenge);
    Receive(CMD_ID, frame);
    explicit_bzero(frame, FRAME_LENGTH);
}

void CommandWithoutChallenge(void)
{
    static uint8_t frame[FRAME_LENGTH];

    Craft(frame, CMD_ID, Bench_Unlock);
    Receive(CMD_ID, frame);
    explicit_bzero(frame, FRAME_LENGTH);
}

void AssertRejected(const char *event)
{
    TEST_ASSERT_NOT_NULL(event);
    TEST_ASSERT_EQUAL_STRING(event, LastEvent);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
}

void AssertStillUnlocks(void)
{
    static uint8_t challenge[LENGTH];
    uint32_t before;

    before = Deliveries;
    RequestChallenge(challenge);
    Command(challenge);
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
    explicit_bzero(challenge, LENGTH);
}

void Press(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Transmit(A_CMD, Bench_Unlock));
}

void Answer(void)
{
    static const uint8_t value[LENGTH] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    static uint8_t frame[FRAME_LENGTH];

    Craft(frame, CHALLENGE_ID, value);
    Receive(CHALLENGE_ID, frame);
    explicit_bzero(frame, FRAME_LENGTH);
}

void Advance(uint32_t ticks)
{
    uint32_t i;

    for (i = 0U; i < ticks; i++)
    {
        Bench_MoveClock(ONE_TICK);
        Challenge_MainFunction();
    }
}

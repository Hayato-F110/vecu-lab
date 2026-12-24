/* 止めておいたフレームをあとで流す攻撃への守り（問い）の単体テスト。SWR-020〜SWR-023。
 * 1つのプログラムで送り手（ecu_a）と受け手（ecu_b）の両方の設定を持ち、フレームを手で受け渡す。
 * 暗号と乱数は本物（wolfSSL）、時計・不揮発メモリー・CAN は差し替える */
#include <string.h>

#include "Bsw.h"
#include "nvm_inline.h"
#include "unity.h"

#define LENGTH (8U)
#define FRAME_LENGTH (32U)
#define TIMEOUT (20U) /* 200 ms */

enum
{
    A_CMD,
    A_START,
    A_CHALLENGE,
    B_CMD,
    B_START,
    B_CHALLENGE,
    MESSAGES
};

/* 送り手と受け手の組の番号だけが違う */
#define MESSAGE(text, id, tx, part, first)                                                                   \
    {.name = (text),                                                                                         \
     .canId = (id),                                                                                          \
     .dataId = (id),                                                                                         \
     .keyId = 1U,                                                                                            \
     .payloadLength = LENGTH,                                                                                \
     .isTx = (tx),                                                                                           \
     .role = (part),                                                                                         \
     .commandIndex = (first),                                                                                \
     .startIndex = (first) + 1U,                                                                             \
     .challengeIndex = (first) + 2U,                                                                         \
     .timeoutTicks = TIMEOUT}

const char *const Bsw_EcuName = "test";
const uint32_t Bsw_TickMs = 10U;
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {
    MESSAGE("A_CMD", 0x120U, true, BSW_ROLE_COMMAND, 0U),
    MESSAGE("A_START", 0x121U, true, BSW_ROLE_START, 0U),
    MESSAGE("A_CHALLENGE", 0x122U, false, BSW_ROLE_CHALLENGE, 0U),
    MESSAGE("B_CMD", 0x120U, false, BSW_ROLE_COMMAND, 3U),
    MESSAGE("B_START", 0x121U, false, BSW_ROLE_START, 3U),
    MESSAGE("B_CHALLENGE", 0x122U, true, BSW_ROLE_CHALLENGE, 3U),
};
const uint8_t Bsw_MessageCount = MESSAGES;

static const uint8_t Unlock[LENGTH] = {1U};
static const uint8_t Zero[LENGTH] = {0U};

static uint32_t Tick;
static uint8_t Sent[3][FRAME_LENGTH]; /* CAN ID ごとの、最後に送ったフレーム */
static uint32_t SentCount[3];
static Std_ReturnType TransmitResult;
static Std_ReturnType WriteResult;
static Std_ReturnType RteResult;
static bool RandomFails;
static uint32_t Deliveries;
static uint32_t Events;
static const char *LastEvent;
static uint64_t NextCounter; /* 試験が作るフレームのカウンター */

uint32_t Os_GetTick(void)
{
    return Tick;
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    const uint32_t i = canId - 0x120U;

    TEST_ASSERT_EQUAL_UINT8(FRAME_LENGTH, length);
    if (TransmitResult == E_OK)
    {
        (void)memcpy(Sent[i], data, length);
        SentCount[i]++;
    }
    return TransmitResult;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    TEST_ASSERT_EQUAL_UINT8(B_CMD, messageIndex); /* 開始の合図と問いは、RTE に渡さない */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(Unlock, payload, LENGTH);
    if (RteResult == E_OK)
    {
        Deliveries++;
    }
    return RteResult;
}

void Dem_Report(const char *event, const char *source)
{
    (void)source;
    LastEvent = event;
    Events++;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    (void)blockId;
    *value = 0U;
    return E_NO_DATA;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    (void)blockId;
    (void)value;
    return WriteResult;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    (void)memset(key, keyId, CSM_KEY_LENGTH);
    return E_OK;
}

/* 鍵の更新は test_keym.c で見る。ここでは呼ばれない */
Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    (void)keyId;
    (void)key;
    return E_NOT_OK;
}

/* 乱数だけを失敗させる（リンカーの --wrap で差し替える） */
Std_ReturnType __real_Crypto_Random(uint8_t *output, uint32_t length);
Std_ReturnType __wrap_Crypto_Random(uint8_t *output, uint32_t length);
Std_ReturnType __wrap_Crypto_Random(uint8_t *output, uint32_t length)
{
    return RandomFails ? E_NOT_OK : __real_Crypto_Random(output, length);
}

void setUp(void)
{
    Tick = UINT32_MAX - 5U; /* 時計の値が一周するところも、いつも通る */
    (void)memset(Sent, 0, sizeof(Sent));
    (void)memset(SentCount, 0, sizeof(SentCount));
    TransmitResult = E_OK;
    WriteResult = E_OK;
    RteResult = E_OK;
    RandomFails = false;
    Deliveries = 0U;
    Events = 0U;
    LastEvent = "";
    NextCounter = 1U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Init());
}

void tearDown(void)
{
}

/* ---- 仕様の「形」の表から作る、フレームの組み立てと読み取り ---- */

static void Nonce(uint32_t id, uint64_t counter, uint8_t *nonce)
{
    (void)memset(nonce, 0, CSM_NONCE_LENGTH);
    nonce[0] = (uint8_t)(id >> 8U);
    nonce[1] = (uint8_t)id;
    for (uint32_t i = 0U; i < 8U; i++)
    {
        nonce[11U - i] = (uint8_t)(counter >> (8U * i));
    }
}

static uint32_t Aad(uint32_t id, const uint8_t *challenge, uint8_t *aad)
{
    const uint8_t head[6] = {0U, 0U, (uint8_t)(id >> 8U), (uint8_t)id, (uint8_t)(id >> 8U), (uint8_t)id};

    (void)memcpy(aad, head, sizeof(head));
    if (challenge != NULL)
    {
        (void)memcpy(&aad[6], challenge, LENGTH);
    }
    return (challenge != NULL) ? 14U : 6U;
}

static void Craft(uint8_t *frame, uint32_t id, uint64_t counter, const uint8_t *payload,
                  const uint8_t *challenge)
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[14];
    const uint32_t aadLength = Aad(id, challenge, aad);
    const Csm_AeadInput in = {
        .nonce = nonce, .aad = aad, .aadLength = aadLength, .input = payload, .inputLength = LENGTH};
    const Csm_AeadOutput out = {.data = &frame[8], .tag = &frame[16]};

    Nonce(id, counter, nonce);
    (void)memcpy(frame, &nonce[4], 8U);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_AeadEncrypt(1U, &in, &out));
}

static void Receive(uint32_t id, const uint8_t *frame)
{
    LastEvent = "";
    SecPdu_RxIndication(id, frame, FRAME_LENGTH);
}

/* ecu_b に開始の合図を送り、返ってきた問いを読む */
static void RequestChallenge(uint8_t *challenge)
{
    uint8_t frame[FRAME_LENGTH];
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[14];
    const uint32_t before = SentCount[2];
    const Csm_AeadInput in = {.nonce = nonce,
                              .aad = aad,
                              .aadLength = Aad(0x122U, NULL, aad),
                              .input = &Sent[2][8],
                              .inputLength = LENGTH,
                              .tag = &Sent[2][16]};

    Craft(frame, 0x121U, NextCounter++, Zero, NULL);
    Receive(0x121U, frame);
    TEST_ASSERT_EQUAL_UINT32(before + 1U, SentCount[2]);
    Nonce(0x122U, 0U, nonce);
    (void)memcpy(&nonce[4], Sent[2], 8U);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_AeadDecrypt(1U, &in, challenge));
}

static void Command(const uint8_t *challenge)
{
    uint8_t frame[FRAME_LENGTH];

    Craft(frame, 0x120U, NextCounter++, Unlock, challenge);
    Receive(0x120U, frame);
}

static void AssertRejected(const char *event)
{
    TEST_ASSERT_EQUAL_STRING(event, LastEvent);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
}

static void AssertStillUnlocks(void)
{
    uint8_t challenge[LENGTH];
    const uint32_t before = Deliveries;

    RequestChallenge(challenge);
    Command(challenge);
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
}

static void Press(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Transmit(A_CMD, Unlock));
}

static void Answer(void)
{
    static const uint8_t value[LENGTH] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    uint8_t frame[FRAME_LENGTH];

    Craft(frame, 0x122U, NextCounter++, value, NULL);
    Receive(0x122U, frame);
}

static void Advance(uint32_t ticks)
{
    for (uint32_t i = 0U; i < ticks; i++)
    {
        Tick++;
        Challenge_MainFunction();
    }
}

/* ---- 受け手と送り手をつないだ、正規の流れ ---- */

static void SWR020_press_start_challenge_command(void)
{
    Press();
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[1]);
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[0]); /* 問いが来るまで、解錠の要求は出さない */
    Receive(0x121U, Sent[1]);
    Receive(0x122U, Sent[2]);
    Receive(0x120U, Sent[0]);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    TEST_ASSERT_EQUAL_UINT32(0U, Events);
}

/* ---- 受け手（ecu_b） ---- */

static void SWR020_new_start_replaces_challenge(void)
{
    uint8_t first[LENGTH];
    uint8_t second[LENGTH];

    RequestChallenge(first);
    RequestChallenge(second);
    TEST_ASSERT_FALSE(memcmp(first, second, LENGTH) == 0);
    Command(first);
    AssertRejected("AUTH_FAILED");
    Command(second);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

static void StartThatCannotIssue(const char *event)
{
    uint8_t challenge[LENGTH];
    uint8_t frame[FRAME_LENGTH];

    RequestChallenge(challenge);
    RandomFails = (strcmp(event, "RANDOM_FAILED") == 0);
    TransmitResult = RandomFails ? E_OK : E_NOT_OK;
    Craft(frame, 0x121U, NextCounter++, Zero, NULL);
    Receive(0x121U, frame);
    TEST_ASSERT_EQUAL_STRING(event, LastEvent);
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[2]);
    RandomFails = false;
    TransmitResult = E_OK;
    Command(challenge); /* 前の問い */
    AssertRejected("CHALLENGE_MISSING");
    Command(Zero); /* 作りかけの値 */
    AssertRejected("CHALLENGE_MISSING");
    AssertStillUnlocks();
}

static void SWR020_random_failure(void)
{
    StartThatCannotIssue("RANDOM_FAILED");
}

static void SWR020_transmit_failure(void)
{
    StartThatCannotIssue("TX_FAILED");
}

static void SWR020_undefined_start_keeps_challenge(void)
{
    uint8_t challenge[LENGTH];
    uint8_t frame[FRAME_LENGTH];

    RequestChallenge(challenge);
    for (uint32_t i = 0U; i < LENGTH; i++)
    {
        uint8_t payload[LENGTH] = {0U};

        payload[i] = 1U;
        Craft(frame, 0x121U, NextCounter++, payload, NULL);
        Receive(0x121U, frame);
        AssertRejected("PAYLOAD_INVALID");
    }
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[2]);
    Command(challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

static void SWR021_expires_exactly_at_timeout(void)
{
    uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Advance(TIMEOUT);
    Command(challenge);
    AssertRejected("CHALLENGE_MISSING");
    RequestChallenge(challenge);
    Advance(TIMEOUT - 1U);
    Command(challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

/* 受信は、期限の切れた問いを片付ける処理より先。片付ける前に届いても断る */
static void SWR021_expired_is_rejected_before_cleanup(void)
{
    uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Tick += TIMEOUT;
    Command(challenge);
    AssertRejected("CHALLENGE_MISSING");
    AssertStillUnlocks();
}

/* 止めておいた要求を、時計が一周するまで待ってから流す */
static void SWR021_expired_never_revives(void)
{
    uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Advance(TIMEOUT);
    Tick -= TIMEOUT; /* 時計が丸一周して（10 ms の周期で約497日）、問いを出した時刻と同じ値になった */
    Command(challenge);
    AssertRejected("CHALLENGE_MISSING");
    AssertStillUnlocks();
}

static void SWR021_expired_keeps_counter(void)
{
    uint8_t challenge[LENGTH];
    uint8_t frame[FRAME_LENGTH];

    RequestChallenge(challenge);
    Craft(frame, 0x120U, 100U, Unlock, challenge);
    Advance(TIMEOUT);
    Receive(0x120U, frame);
    AssertRejected("CHALLENGE_MISSING");
    RequestChallenge(challenge);
    Craft(frame, 0x120U, 100U, Unlock, challenge); /* 同じカウンター */
    Receive(0x120U, frame);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

static void SWR021_challenge_is_used_once(void)
{
    uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Command(challenge);
    Command(challenge);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_MISSING", LastEvent);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    AssertStillUnlocks();
}

static void SWR021_invalid_value_uses_up(void)
{
    uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    RteResult = E_NOT_OK;
    Command(challenge);
    AssertRejected("PAYLOAD_INVALID");
    RteResult = E_OK;
    Command(challenge);
    AssertRejected("CHALLENGE_MISSING");
    AssertStillUnlocks();
}

static void SWR021_store_failure_uses_up(void)
{
    uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    WriteResult = E_NOT_OK;
    Command(challenge);
    AssertRejected("NVM_WRITE_FAILED");
    WriteResult = E_OK;
    Command(challenge);
    AssertRejected("CHALLENGE_MISSING");
    AssertStillUnlocks();
}

static void SWR021_rejection_keeps_challenge(void)
{
    uint8_t challenge[LENGTH];
    uint8_t other[LENGTH];
    uint8_t old[FRAME_LENGTH];
    uint8_t frame[FRAME_LENGTH];

    RequestChallenge(challenge);
    Craft(old, 0x120U, NextCounter++, Unlock, challenge);
    Receive(0x120U, old);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    Deliveries = 0U;

    RequestChallenge(challenge);
    Receive(0x120U, old);
    AssertRejected("FRESHNESS_FAILED");
    (void)memcpy(other, challenge, sizeof(other));
    other[7] ^= 1U;
    Command(other);
    AssertRejected("AUTH_FAILED");
    Command(NULL);
    AssertRejected("AUTH_FAILED");

    Craft(frame, 0x120U, 0x100U, Unlock, challenge);
    for (uint32_t bit = 0U; bit < (FRAME_LENGTH * 8U); bit++)
    {
        frame[bit / 8U] ^= (uint8_t)(1U << (bit % 8U));
        Receive(0x120U, frame);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, Deliveries, "flipped bit was accepted");
        frame[bit / 8U] ^= (uint8_t)(1U << (bit % 8U));
    }
    for (uint8_t length = 0U; length <= 64U; length++)
    {
        uint8_t data[64] = {0U};

        (void)memcpy(data, frame, sizeof(frame));
        if (length != FRAME_LENGTH)
        {
            SecPdu_RxIndication(0x120U, data, length);
            AssertRejected("LENGTH_INVALID");
        }
    }
    Receive(0x120U, frame);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

/* ---- 送り手（ecu_a） ---- */

static void SWR022_answers_only_within_timeout(void)
{
    Press();
    Tick += TIMEOUT; /* 時間切れの処理より先に、問いが届いた場合 */
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", LastEvent);
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[0]);
    Press();
    Advance(TIMEOUT - 1U);
    Answer();
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[0]);
}

static void SWR022_answers_once(void)
{
    Press();
    Answer();
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", LastEvent);
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[0]);
    Advance(TIMEOUT); /* 答えたあとは、時間切れを記録しない */
    TEST_ASSERT_EQUAL_UINT32(1U, Events);
}

static void SWR022_does_not_answer_without_press(void)
{
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", LastEvent);
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[0]);
}

static void SWR023_gives_up_once_at_timeout(void)
{
    Press();
    Advance(TIMEOUT - 1U);
    TEST_ASSERT_EQUAL_UINT32(0U, Events);
    Advance(1U);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_TIMEOUT", LastEvent);
    Advance(3U * TIMEOUT);
    TEST_ASSERT_EQUAL_UINT32(1U, Events);
}

static void SWR023_second_press_restarts(void)
{
    Press();
    Advance(TIMEOUT - 5U);
    Press();
    TEST_ASSERT_EQUAL_UINT32(2U, SentCount[1]);
    Advance(TIMEOUT - 1U);
    TEST_ASSERT_EQUAL_UINT32(0U, Events);
    Answer();
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[0]);
}

static void SWR023_failed_start_does_not_wait(void)
{
    TransmitResult = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, Unlock));
    TEST_ASSERT_EQUAL_STRING("TX_FAILED", LastEvent);
    TransmitResult = E_OK;
    Answer();
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED", LastEvent);
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR020_press_start_challenge_command);
    RUN_TEST(SWR020_new_start_replaces_challenge);
    RUN_TEST(SWR020_random_failure);
    RUN_TEST(SWR020_transmit_failure);
    RUN_TEST(SWR020_undefined_start_keeps_challenge);
    RUN_TEST(SWR021_expires_exactly_at_timeout);
    RUN_TEST(SWR021_expired_is_rejected_before_cleanup);
    RUN_TEST(SWR021_expired_never_revives);
    RUN_TEST(SWR021_expired_keeps_counter);
    RUN_TEST(SWR021_challenge_is_used_once);
    RUN_TEST(SWR021_invalid_value_uses_up);
    RUN_TEST(SWR021_store_failure_uses_up);
    RUN_TEST(SWR021_rejection_keeps_challenge);
    RUN_TEST(SWR022_answers_only_within_timeout);
    RUN_TEST(SWR022_answers_once);
    RUN_TEST(SWR022_does_not_answer_without_press);
    RUN_TEST(SWR023_gives_up_once_at_timeout);
    RUN_TEST(SWR023_second_press_restarts);
    RUN_TEST(SWR023_failed_start_does_not_wait);
    return UNITY_END();
}

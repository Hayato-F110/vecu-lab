/* 止めておいたフレームをあとで流す攻撃への守り（問い）の単体テスト。受け手（ecu_b）と、正規の流れ。SWR-020・SWR-021。
 * 送り手は test_challenge_sender.c */
#include <string.h>

#include "SecPdu.h"
#include "Std_Types.h"
#include "challenge_bench.h"
#include "exchange.h"
#include "unity.h"

#define REST_OF_LAP (4294967276U) /* TIMEOUT 進んだ時計が、一周して元の値に戻るまで */
#define OLD_COUNTER (2U)          /* 先に使う要求のカウンター */
#define NEW_COUNTER (0x100U)      /* あとから使う要求のカウンター */
#define CAN_FD_LENGTH (64U)
#define TEXT_AUTH_FAILED ("AUTH_FAILED")
#define TEXT_CHALLENGE_MISSING ("CHALLENGE_MISSING")
#define TEXT_FRESHNESS_FAILED ("FRESHNESS_FAILED")
#define TEXT_LENGTH_INVALID ("LENGTH_INVALID")
#define TEXT_NVM_WRITE_FAILED ("NVM_WRITE_FAILED")
#define TEXT_PAYLOAD_INVALID ("PAYLOAD_INVALID")
#define TEXT_RANDOM_FAILED ("RANDOM_FAILED")
#define TEXT_TX_FAILED ("TX_FAILED")
#define SAME_COUNTER (100U) /* 期限切れの要求と、あとの要求の両方で使う */
#define LENGTHS (65U)       /* 0〜CAN_FD_LENGTH の、長さの数 */

static void constants_agree(void);
static void StartThatCannotIssue(const char *event);
static void SWR020_press_start_challenge_command(void);
static void SWR020_new_start_replaces_challenge(void);
static void SWR020_random_failure(void);
static void SWR020_transmit_failure(void);
static void SWR020_undefined_start_keeps_challenge(void);
static void SWR051_own_failure_to_issue(void);
static void SWR021_expires_exactly_at_timeout(void);
static void SWR021_expired_is_rejected_before_cleanup(void);
static void SWR049_jump_before_timeout_is_accepted(void);
static void SWR021_expired_never_revives(void);
static void SWR021_expired_keeps_counter(void);
static void SWR021_challenge_is_used_once(void);
static void SWR021_invalid_value_uses_up(void);
static void SWR021_store_failure_uses_up(void);
static void SWR021_rejection_keeps_challenge(void);
static void AssertFlippedBitsRejected(uint8_t *frame);
static void AssertWrongLengthsRejected(const uint8_t *frame);

static uint8_t Before[LENGTH]; /* 失敗させる前に出させた問い */

void setUp(void)
{
    Bench_Start();
}

void tearDown(void)
{
}

static void SWR020_press_start_challenge_command(void)
{
    const uint8_t *sent;

    Press();
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(START));
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_SentCount(CMD)); /* 問いが来るまで、解錠の要求は出さない */
    sent = Bench_Sent(START);
    Receive(START_ID, sent);
    sent = Bench_Sent(CHALLENGE);
    Receive(CHALLENGE_ID, sent);
    sent = Bench_Sent(CMD);
    Receive(CMD_ID, sent);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Events());
}

static void SWR020_new_start_replaces_challenge(void)
{
    static uint8_t first[LENGTH];
    static uint8_t second[LENGTH];
    int difference;

    RequestChallenge(first);
    RequestChallenge(second);
    difference = memcmp(first, second, LENGTH);
    TEST_ASSERT_NOT_EQUAL_INT(0, difference);
    Command(first);
    AssertRejected(TEXT_AUTH_FAILED);
    Command(second);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    explicit_bzero(first, LENGTH);
    explicit_bzero(second, LENGTH);
}

/* 問いを出せない開始の合図を受けたら、event を記録し、前の問い（Before）も使えなくする */
static void StartThatCannotIssue(const char *event)
{
    static uint8_t frame[FRAME_LENGTH];

    TEST_ASSERT_NOT_NULL(event);
    Craft(frame, START_ID, Bench_Zero);
    Receive(START_ID, frame);
    TEST_ASSERT_EQUAL_STRING(event, Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(CHALLENGE));
    Bench_SetRandomFails(FALSE);
    Bench_SetTransmitResult(E_OK);
    Command(Before); /* 前の問い */
    AssertRejected(TEXT_CHALLENGE_MISSING);
    Command(Bench_Zero); /* 作りかけの値 */
    AssertRejected(TEXT_CHALLENGE_MISSING);
    AssertStillUnlocks();
    explicit_bzero(frame, FRAME_LENGTH);
}

static void SWR020_random_failure(void)
{
    RequestChallenge(Before);
    Bench_SetRandomFails(TRUE);
    StartThatCannotIssue(TEXT_RANDOM_FAILED);
}

static void SWR020_transmit_failure(void)
{
    RequestChallenge(Before);
    Bench_SetTransmitResult(E_NOT_OK);
    StartThatCannotIssue(TEXT_TX_FAILED);
}

/* この ECU の都合で問いを返せないときは、相手は動いていると知らせる。返せたときと、中身の誤りでは、知らせない
 */
static void SWR051_own_failure_to_issue(void)
{
    static uint8_t frame[FRAME_LENGTH];

    RequestChallenge(Before);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals());
    Craft(frame, START_ID, Bench_Unlock);
    Receive(START_ID, frame);
    TEST_ASSERT_EQUAL_UINT32(0U, Bench_Arrivals());
    Bench_SetRandomFails(TRUE);
    Craft(frame, START_ID, Bench_Zero);
    Receive(START_ID, frame);
    TEST_ASSERT_EQUAL_STRING(TEXT_RANDOM_FAILED, Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Arrivals());
    Bench_SetRandomFails(FALSE);
    Bench_SetTransmitResult(E_NOT_OK);
    Craft(frame, START_ID, Bench_Zero);
    Receive(START_ID, frame);
    TEST_ASSERT_EQUAL_STRING(TEXT_TX_FAILED, Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(2U, Bench_Arrivals());
    Bench_SetTransmitResult(E_OK);
    AssertStillUnlocks();
    explicit_bzero(frame, FRAME_LENGTH);
}

static void SWR020_undefined_start_keeps_challenge(void)
{
    uint32_t i;
    static uint8_t challenge[LENGTH];
    static uint8_t frame[FRAME_LENGTH];
    static uint8_t payload[LENGTH];

    RequestChallenge(challenge);
    for (i = 0U; i < LENGTH; i++)
    {
        explicit_bzero(payload, LENGTH);
        payload[i] = 1U;
        Craft(frame, START_ID, payload);
        Receive(START_ID, frame);
        AssertRejected(TEXT_PAYLOAD_INVALID);
    }
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_SentCount(CHALLENGE));
    Command(challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    explicit_bzero(challenge, LENGTH);
    explicit_bzero(frame, FRAME_LENGTH);
    explicit_bzero(payload, LENGTH);
}

static void SWR021_expires_exactly_at_timeout(void)
{
    static uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Advance(TIMEOUT);
    Command(challenge);
    AssertRejected(TEXT_CHALLENGE_MISSING);
    RequestChallenge(challenge);
    Advance(TIMEOUT_LAST);
    Command(challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    explicit_bzero(challenge, LENGTH);
}

/* 受信は、期限の切れた問いを片付ける処理より先。片付ける前に届いても断る */
static void SWR021_expired_is_rejected_before_cleanup(void)
{
    static uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Bench_MoveClock(TIMEOUT);
    Command(challenge);
    AssertRejected(TEXT_CHALLENGE_MISSING);
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

/* ECU が止まって番号が一度に進んでも、期限の前なら受け入れる */
static void SWR049_jump_before_timeout_is_accepted(void)
{
    static uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Bench_MoveClock(TIMEOUT_LAST);
    Command(challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    explicit_bzero(challenge, LENGTH);
}

/* 止めておいた要求を、時計が一周するまで待ってから流す */
static void SWR021_expired_never_revives(void)
{
    static uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Advance(TIMEOUT);
    /* 時計が一周して（10 ms の周期で約497日）、問いを出した時刻と同じ値になった */
    Bench_MoveClock(REST_OF_LAP);
    Command(challenge);
    AssertRejected(TEXT_CHALLENGE_MISSING);
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

static void SWR021_expired_keeps_counter(void)
{
    static uint8_t challenge[LENGTH];
    static uint8_t frame[FRAME_LENGTH];

    RequestChallenge(challenge);
    CraftCommand(frame, SAME_COUNTER, challenge);
    Advance(TIMEOUT);
    Receive(CMD_ID, frame);
    AssertRejected(TEXT_CHALLENGE_MISSING);
    RequestChallenge(challenge);
    CraftCommand(frame, SAME_COUNTER, challenge); /* 同じカウンター */
    Receive(CMD_ID, frame);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    explicit_bzero(challenge, LENGTH);
    explicit_bzero(frame, FRAME_LENGTH);
}

static void SWR021_challenge_is_used_once(void)
{
    static uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Command(challenge);
    Command(challenge);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_MISSING", Bench_LastEvent());
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

static void SWR021_invalid_value_uses_up(void)
{
    static uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Bench_SetRteResult(E_NOT_OK);
    Command(challenge);
    AssertRejected(TEXT_PAYLOAD_INVALID);
    Bench_SetRteResult(E_OK);
    Command(challenge);
    AssertRejected(TEXT_CHALLENGE_MISSING);
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

static void SWR021_store_failure_uses_up(void)
{
    static uint8_t challenge[LENGTH];

    RequestChallenge(challenge);
    Bench_SetWriteResult(E_NOT_OK);
    Command(challenge);
    AssertRejected(TEXT_NVM_WRITE_FAILED);
    Bench_SetWriteResult(E_OK);
    Command(challenge);
    AssertRejected(TEXT_CHALLENGE_MISSING);
    AssertStillUnlocks();
    explicit_bzero(challenge, LENGTH);
}

static void SWR021_rejection_keeps_challenge(void)
{
    static uint8_t challenge[LENGTH];
    static uint8_t other[LENGTH];
    static uint8_t old[FRAME_LENGTH];
    static uint8_t frame[FRAME_LENGTH];

    RequestChallenge(challenge);
    CraftCommand(old, OLD_COUNTER, challenge);
    Receive(CMD_ID, old);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    Bench_ClearDeliveries();

    RequestChallenge(challenge);
    Receive(CMD_ID, old);
    AssertRejected(TEXT_FRESHNESS_FAILED);
    (void)memcpy(other, challenge, LENGTH);
    other[LENGTH - 1U] ^= 1U;
    Command(other);
    AssertRejected(TEXT_AUTH_FAILED);
    CommandWithoutChallenge();
    AssertRejected(TEXT_AUTH_FAILED);

    CraftCommand(frame, NEW_COUNTER, challenge);
    AssertFlippedBitsRejected(frame);
    AssertWrongLengthsRejected(frame);
    Receive(CMD_ID, frame);
    TEST_ASSERT_EQUAL_UINT32(1U, Bench_Deliveries());
    explicit_bzero(challenge, LENGTH);
    explicit_bzero(other, LENGTH);
    explicit_bzero(old, FRAME_LENGTH);
    explicit_bzero(frame, FRAME_LENGTH);
}

/* 1ビットだけ変えたフレームは、どのビットでも断る。frame は元に戻す */
static void AssertFlippedBitsRejected(uint8_t *frame)
{
    uint32_t i;
    uint32_t place;
    uint32_t bit;

    TEST_ASSERT_NOT_NULL(frame);
    for (i = 0U; i < FRAME_LENGTH; i++)
    {
        for (place = 0U; place < BITS_PER_BYTE; place++)
        {
            bit = 1U << place;
            frame[i] ^= (uint8_t)bit;
            Receive(CMD_ID, frame);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, Bench_Deliveries(), "flipped bit was accepted");
            frame[i] ^= (uint8_t)bit;
        }
    }
}

/* CAN FD で送れるどの長さでも、決まった長さでなければ断る */
static void AssertWrongLengthsRejected(const uint8_t *frame)
{
    static uint8_t data[CAN_FD_LENGTH];
    uint8_t length;

    TEST_ASSERT_NOT_NULL(frame);
    explicit_bzero(data, CAN_FD_LENGTH);
    (void)memcpy(data, frame, FRAME_LENGTH);
    for (length = 0U; length < LENGTHS; length++)
    {
        if (length != FRAME_LENGTH)
        {
            SecPdu_RxIndication(CMD_ID, data, length);
            AssertRejected(TEXT_LENGTH_INVALID);
        }
        else
        {
            /* 正しい長さ。最後に確かめる */
        }
    }
    explicit_bzero(data, CAN_FD_LENGTH);
}

/* 数で書いた定数が、元の値とずれていないか（規約の C08-02） */
static void constants_agree(void)
{
    uint64_t expected;

    expected = (uint64_t)(REST_OF_LAP + TIMEOUT);
    TEST_ASSERT_EQUAL_UINT64(expected, 0U);
    expected = (uint64_t)(EXCHANGE_LENGTH);
    TEST_ASSERT_EQUAL_UINT64(expected, LENGTH);
    expected = (uint64_t)(TIMEOUT - 1U);
    TEST_ASSERT_EQUAL_UINT64(expected, TIMEOUT_LAST);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(constants_agree);
    RUN_TEST(SWR020_press_start_challenge_command);
    RUN_TEST(SWR020_new_start_replaces_challenge);
    RUN_TEST(SWR020_random_failure);
    RUN_TEST(SWR020_transmit_failure);
    RUN_TEST(SWR020_undefined_start_keeps_challenge);
    RUN_TEST(SWR051_own_failure_to_issue);
    RUN_TEST(SWR021_expires_exactly_at_timeout);
    RUN_TEST(SWR021_expired_is_rejected_before_cleanup);
    RUN_TEST(SWR049_jump_before_timeout_is_accepted);
    RUN_TEST(SWR021_expired_never_revives);
    RUN_TEST(SWR021_expired_keeps_counter);
    RUN_TEST(SWR021_challenge_is_used_once);
    RUN_TEST(SWR021_invalid_value_uses_up);
    RUN_TEST(SWR021_store_failure_uses_up);
    RUN_TEST(SWR021_rejection_keeps_challenge);
    failed = UNITY_END();
    return failed;
}

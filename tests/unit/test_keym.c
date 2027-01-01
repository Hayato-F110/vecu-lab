/* 鍵の更新の単体テスト（SWR-030〜SWR-034・SWR-036）。
 * 1つのプログラムで、解錠の要求の送り手と受け手の両方の設定を持つ。暗号は本物（wolfSSL）、
 * 時計・不揮発メモリー・CAN は差し替える */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "BswM.h"
#include "CanIf.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "KeyM.h"
#include "NvM.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "Std_Types.h"
#include "count.h"
#include "exchange.h"
#include "frame.h"
#include "keym_config.h"
#include "unity.h"

#define WRONG_IDS (4U) /* 解錠用の鍵でない番号の、見本の数 */
#define EVENTS_LENGTH (256U)
#define FIRST_KEY (0x11)
#define SECOND_KEY (0x22)
#define THIRD_KEY (0x33)
#define TEXT_DENIED_MOVING ("KEY_UPDATE_DENIED_MOVING ")
#define TEXT_DENIED_SPEED_UNKNOWN ("KEY_UPDATE_DENIED_SPEED_UNKNOWN ")
#define EVENT_FORMAT ("%s ")

static Frame_Message NextMessage(uint32_t id, const uint8_t *payload, uint32_t length);
static Std_ReturnType ReadSent(uint32_t id, const uint8_t *key, uint8_t *payload);
static void MakePayload(uint8_t *payload, uint8_t keyId, const uint8_t *key);
static void SendUpdate(const uint8_t *payload);
static void Update(void);
static void RequestChallenge(const uint8_t *key, uint8_t *challenge);
static void Command(const uint8_t *key, const uint8_t *challenge);
static void AssertUnlocksWith(const uint8_t *key);
static void SWR030_update_replaces_key(void);
static void SWR033_old_key_is_rejected_at_once(void);
static void SWR033_update_cancels_challenge_and_request(void);
static void AssertRejectedPayload(const uint8_t *payload);
static void SWR030_undefined_payload_changes_nothing(void);
static void SWR030_almost_equal_to_update_key_is_accepted(void);
static void SWR031_store_failure_keeps_old_key(void);
static void SWR034_status_carries_counter_under_new_key(void);
static void SWR034_status_failure_does_not_undo(void);
static void AssertDenied(const char *event);
static void SWR036_updates_only_when_stopped(void);
static void SWR036_payload_is_checked_first(void);

static const uint8_t Unlock[EXCHANGE_LENGTH] = {1U};
static uint8_t OldKey[CSM_KEY_LENGTH];
static uint8_t NewKey[CSM_KEY_LENGTH];
static uint8_t UpdateKey[CSM_KEY_LENGTH];

static uint8_t Stored[CSM_KEY_LENGTH]; /* 不揮発メモリーの中の解錠用の鍵 */
static uint32_t KeyWrites;
static Std_ReturnType KeyWriteResult;
static uint8_t Sent[SMALL_FRAME]; /* 最後に送ったフレーム */
static uint32_t SentId;
static uint32_t TransmitCount;
static Std_ReturnType TransmitResult;
static uint32_t Deliveries;
static char Events[EVENTS_LENGTH]; /* 起きた順に、空白で区切って並べる */
static uint64_t NextCounter;

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    TEST_ASSERT_NOT_NULL(data);
    TEST_ASSERT_EQUAL_UINT8(SMALL_FRAME, length);
    if (TransmitResult == E_OK)
    {
        (void)memcpy(Sent, data, SMALL_FRAME);
        SentId = canId;
        Count_Up(&TransmitCount);
    }
    else
    {
        /* 送れなかった。最後に送ったフレームは変えない */
    }
    return TransmitResult;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;

    TEST_ASSERT_EQUAL_UINT8(B_CMD, messageIndex); /* 鍵の更新は、RTE に渡さない（SWC は鍵を知らない） */
    TEST_ASSERT_NOT_NULL(payload);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(Unlock, payload, EXCHANGE_LENGTH);
    Count_Up(&Deliveries);
    result = E_OK;
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    size_t used;
    size_t room;
    int written;

    TEST_ASSERT_NOT_NULL(event);
    (void)source;
    used = strlen(Events);
    room = EVENTS_LENGTH - used;
    written = snprintf(&Events[used], room, EVENT_FORMAT, event);
    TEST_ASSERT_GREATER_THAN_INT(0, written);
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(key);
    if (keyId == EXCHANGE_KEY)
    {
        (void)memcpy(key, Stored, CSM_KEY_LENGTH);
    }
    else
    {
        (void)memcpy(key, UpdateKey, CSM_KEY_LENGTH);
    }
    result = E_OK;
    return result;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    TEST_ASSERT_EQUAL_UINT8(EXCHANGE_KEY, keyId);
    TEST_ASSERT_NOT_NULL(key);
    Count_Up(&KeyWrites);
    if (KeyWriteResult == E_OK)
    {
        (void)memcpy(Stored, key, CSM_KEY_LENGTH);
    }
    else
    {
        /* 保存の失敗。前の鍵のまま */
    }
    return KeyWriteResult;
}

void setUp(void)
{
    size_t length;

    (void)memset(OldKey, FIRST_KEY, CSM_KEY_LENGTH);
    (void)memset(NewKey, SECOND_KEY, CSM_KEY_LENGTH);
    (void)memset(UpdateKey, THIRD_KEY, CSM_KEY_LENGTH);
    (void)memcpy(Stored, OldKey, CSM_KEY_LENGTH);
    KeyWrites = 0U;
    KeyWriteResult = E_OK;
    length = sizeof(Sent);
    explicit_bzero(Sent, length);
    SentId = 0U;
    TransmitCount = 0U;
    TransmitResult = E_OK;
    Deliveries = 0U;
    Events[0] = '\0';
    NextCounter = 1U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Init());
    BswM_Init();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
}

void tearDown(void)
{
}

/* 次のカウンターで、問いを使わないメッセージを用意する */
static Frame_Message NextMessage(uint32_t id, const uint8_t *payload, uint32_t length)
{
    Frame_Message message;

    TEST_ASSERT_NOT_NULL(payload);
    message.counter = Count_Take(&NextCounter);
    message.payload = payload;
    message.challenge = NULL;
    message.id = id;
    message.length = length;
    return message;
}

static Std_ReturnType ReadSent(uint32_t id, const uint8_t *key, uint8_t *payload)
{
    Std_ReturnType result;
    Frame_Reading reading;

    TEST_ASSERT_NOT_NULL(key);
    TEST_ASSERT_NOT_NULL(payload);
    TEST_ASSERT_EQUAL_HEX32(id, SentId);
    reading.payload = payload;
    reading.id = id;
    reading.length = EXCHANGE_LENGTH;
    result = Frame_Read(Sent, key, reading);
    return result;
}

static void MakePayload(uint8_t *payload, uint8_t keyId, const uint8_t *key)
{
    TEST_ASSERT_NOT_NULL(payload);
    TEST_ASSERT_NOT_NULL(key);
    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
    payload[0] = keyId;
    (void)memcpy(&payload[KEYM_KEY_AT], key, CSM_KEY_LENGTH);
}

static void SendUpdate(const uint8_t *payload)
{
    static uint8_t frame[UPDATE_FRAME];
    Frame_Message message;

    TEST_ASSERT_NOT_NULL(payload);
    message = NextMessage(UPDATE_ID, payload, KEYM_UPDATE_LENGTH);
    Frame_Make(frame, UpdateKey, message);
    SecPdu_RxIndication(UPDATE_ID, frame, UPDATE_FRAME);
    explicit_bzero(frame, UPDATE_FRAME);
}

static void Update(void)
{
    static uint8_t payload[KEYM_UPDATE_LENGTH];

    MakePayload(payload, EXCHANGE_KEY, NewKey);
    SendUpdate(payload);
    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
}

/* 開始の合図を送り、返ってきた問いを読む */
static void RequestChallenge(const uint8_t *key, uint8_t *challenge)
{
    static const uint8_t zero[EXCHANGE_LENGTH] = {0U};
    static uint8_t frame[SMALL_FRAME];
    Frame_Message message;

    TEST_ASSERT_NOT_NULL(key);
    TEST_ASSERT_NOT_NULL(challenge);
    message = NextMessage(START_ID, zero, EXCHANGE_LENGTH);
    Frame_Make(frame, key, message);
    SecPdu_RxIndication(START_ID, frame, SMALL_FRAME);
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSent(CHALLENGE_ID, key, challenge));
    explicit_bzero(frame, SMALL_FRAME);
}

static void Command(const uint8_t *key, const uint8_t *challenge)
{
    static uint8_t frame[SMALL_FRAME];
    Frame_Message message;

    TEST_ASSERT_NOT_NULL(key);
    TEST_ASSERT_NOT_NULL(challenge);
    message = NextMessage(CMD_ID, Unlock, EXCHANGE_LENGTH);
    message.challenge = challenge;
    Frame_Make(frame, key, message);
    SecPdu_RxIndication(CMD_ID, frame, SMALL_FRAME);
    explicit_bzero(frame, SMALL_FRAME);
}

static void AssertUnlocksWith(const uint8_t *key)
{
    static uint8_t challenge[EXCHANGE_LENGTH];
    uint32_t before;

    TEST_ASSERT_NOT_NULL(key);
    before = Deliveries;
    RequestChallenge(key, challenge);
    Command(key, challenge);
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
    explicit_bzero(challenge, EXCHANGE_LENGTH);
}

/* ---- テスト ---- */

static void SWR030_update_replaces_key(void)
{
    AssertUnlocksWith(OldKey);
    Update();
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED ", Events);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(NewKey, Stored, CSM_KEY_LENGTH);
    AssertUnlocksWith(NewKey);
}

/* 新しい鍵で出させた問いを使っても、前の鍵で作った要求は通らない */
static void SWR033_old_key_is_rejected_at_once(void)
{
    static uint8_t challenge[EXCHANGE_LENGTH];

    Update();
    RequestChallenge(NewKey, challenge);
    Command(OldKey, challenge);
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED AUTH_FAILED ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    Command(NewKey, challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    explicit_bzero(challenge, EXCHANGE_LENGTH);
}

static void SWR033_update_cancels_challenge_and_request(void)
{
    static const uint8_t value[EXCHANGE_LENGTH] = {9U};
    static uint8_t challenge[EXCHANGE_LENGTH];
    static uint8_t frame[SMALL_FRAME];
    Frame_Message message;
    uint32_t transmits;

    RequestChallenge(OldKey, challenge);
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Transmit(A_CMD, Unlock));
    Update();
    transmits = TransmitCount;
    Command(NewKey, challenge);
    message = NextMessage(CHALLENGE_ID, value, EXCHANGE_LENGTH);
    Frame_Make(frame, NewKey, message);
    SecPdu_RxIndication(CHALLENGE_ID, frame, SMALL_FRAME);
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED CHALLENGE_MISSING CHALLENGE_UNEXPECTED ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    TEST_ASSERT_EQUAL_UINT32(transmits, TransmitCount);
    AssertUnlocksWith(NewKey);
    explicit_bzero(challenge, EXCHANGE_LENGTH);
    explicit_bzero(frame, SMALL_FRAME);
}

static void AssertRejectedPayload(const uint8_t *payload)
{
    static uint8_t challenge[EXCHANGE_LENGTH];
    static uint32_t before;

    TEST_ASSERT_NOT_NULL(payload);
    before = Deliveries;
    Events[0] = '\0';
    RequestChallenge(OldKey, challenge);
    SendUpdate(payload);
    TEST_ASSERT_EQUAL_STRING("PAYLOAD_INVALID ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, KeyWrites);
    TEST_ASSERT_EQUAL_HEX32(CHALLENGE_ID, SentId); /* 返事を送っていない */
    Command(OldKey, challenge);                    /* 前の鍵も、前の問いも、そのまま使える */
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
    explicit_bzero(challenge, EXCHANGE_LENGTH);
    before = 0U;
}

static void SWR030_undefined_payload_changes_nothing(void)
{
    static uint32_t i;
    static const uint8_t wrongIds[WRONG_IDS] = {0U, UPDATE_KEY, 3U, 255U};
    static uint8_t payload[KEYM_UPDATE_LENGTH];

    for (i = 0U; i < WRONG_IDS; i++)
    {
        MakePayload(payload, wrongIds[i], NewKey);
        AssertRejectedPayload(payload);
    }
    for (i = 1U; i < KEYM_KEY_AT; i++)
    {
        MakePayload(payload, EXCHANGE_KEY, NewKey);
        payload[i] = 0x80U;
        AssertRejectedPayload(payload);
    }
    MakePayload(payload, EXCHANGE_KEY, UpdateKey); /* 用途の違う鍵を、同じ値にしない */
    AssertRejectedPayload(payload);
    Update();
    AssertUnlocksWith(NewKey);
    i = 0U;
    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
}

/* 1バイトだけ違う鍵は、同じ値ではない */
static void SWR030_almost_equal_to_update_key_is_accepted(void)
{
    uint32_t i;

    for (i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        (void)memcpy(NewKey, UpdateKey, CSM_KEY_LENGTH);
        NewKey[i] ^= 0x01U;
        Update();
        AssertUnlocksWith(NewKey);
    }
}

static void SWR031_store_failure_keeps_old_key(void)
{
    static uint8_t challenge[EXCHANGE_LENGTH];

    KeyWriteResult = E_NOT_OK;
    RequestChallenge(OldKey, challenge);
    Update();
    TEST_ASSERT_EQUAL_STRING("KEY_STORE_FAILED ", Events);
    TEST_ASSERT_EQUAL_UINT32(1U, KeyWrites);
    TEST_ASSERT_EQUAL_HEX32(CHALLENGE_ID, SentId); /* 返事を送っていない */
    Command(OldKey, challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    KeyWriteResult = E_OK;
    Update();
    AssertUnlocksWith(NewKey);
    explicit_bzero(challenge, EXCHANGE_LENGTH);
}

static void SWR034_status_carries_counter_under_new_key(void)
{
    static const uint8_t expected[EXCHANGE_LENGTH] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    static uint8_t payload[EXCHANGE_LENGTH];

    explicit_bzero(payload, EXCHANGE_LENGTH);
    NextCounter = 0x0102030405060708U;
    Update();
    TEST_ASSERT_EQUAL_UINT32(1U, TransmitCount);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, ReadSent(STATUS_ID, OldKey, payload));
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSent(STATUS_ID, NewKey, payload));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, payload, EXCHANGE_LENGTH);
    explicit_bzero(payload, EXCHANGE_LENGTH);
}

static void SWR034_status_failure_does_not_undo(void)
{
    TransmitResult = E_NOT_OK;
    Update();
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED TX_FAILED ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, TransmitCount);
    TransmitResult = E_OK;
    AssertUnlocksWith(NewKey);
    Update(); /* 同じ鍵でもう一度。道具が送り直した場合 */
    TEST_ASSERT_EQUAL_HEX32(STATUS_ID, SentId);
    AssertUnlocksWith(NewKey);
}

static void AssertDenied(const char *event)
{
    static uint8_t challenge[EXCHANGE_LENGTH];
    static uint8_t payload[KEYM_UPDATE_LENGTH];
    static uint32_t before;

    TEST_ASSERT_NOT_NULL(event);
    before = Deliveries;
    Events[0] = '\0';
    RequestChallenge(OldKey, challenge);
    Update();
    TEST_ASSERT_EQUAL_STRING(event, Events); /* 理由は1つだけ */
    TEST_ASSERT_EQUAL_UINT32(0U, KeyWrites);
    TEST_ASSERT_EQUAL_HEX32(CHALLENGE_ID, SentId); /* 返事を送っていない */
    Command(OldKey, challenge);                    /* 前の鍵も、前の問いも、そのまま使える */
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
    /* E_NOT_OK を返すと、SecPdu が「中身の誤り」も記録してしまう */
    MakePayload(payload, EXCHANGE_KEY, NewKey);
    TEST_ASSERT_EQUAL_UINT8(E_OK, KeyM_OnUpdate(UPDATE, NextCounter, payload));
    TEST_ASSERT_EQUAL_UINT32(0U, KeyWrites);
    explicit_bzero(challenge, EXCHANGE_LENGTH);
    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
    before = 0U;
}

static void SWR036_updates_only_when_stopped(void)
{
    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    AssertDenied(TEXT_DENIED_MOVING);
    BswM_SetVehicleMotion(BSWM_MOTION_UNKNOWN);
    AssertDenied(TEXT_DENIED_SPEED_UNKNOWN);
    BswM_Init(); /* 起動の直後 */
    AssertDenied(TEXT_DENIED_SPEED_UNKNOWN);
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Update();
    AssertUnlocksWith(NewKey);
}

/* 中身が決まりと違うときは、走行中でも、中身の誤りとして断る */
static void SWR036_payload_is_checked_first(void)
{
    static uint8_t payload[KEYM_UPDATE_LENGTH];

    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    MakePayload(payload, UPDATE_KEY, NewKey);
    AssertRejectedPayload(payload);
    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
}

int main(void)
{
    int failed;

    UNITY_BEGIN();
    RUN_TEST(SWR030_update_replaces_key);
    RUN_TEST(SWR033_old_key_is_rejected_at_once);
    RUN_TEST(SWR033_update_cancels_challenge_and_request);
    RUN_TEST(SWR030_undefined_payload_changes_nothing);
    RUN_TEST(SWR030_almost_equal_to_update_key_is_accepted);
    RUN_TEST(SWR031_store_failure_keeps_old_key);
    RUN_TEST(SWR034_status_carries_counter_under_new_key);
    RUN_TEST(SWR034_status_failure_does_not_undo);
    RUN_TEST(SWR036_updates_only_when_stopped);
    RUN_TEST(SWR036_payload_is_checked_first);
    failed = UNITY_END();
    return failed;
}

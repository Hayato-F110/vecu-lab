/* 鍵の更新の単体テスト（SWR-030〜SWR-034）。
 * 1つのプログラムで、解錠の要求の送り手と受け手の両方の設定を持つ。暗号は本物（wolfSSL）、
 * 時計・不揮発メモリー・CAN は差し替える */
#include <string.h>

#include "Bsw.h"
#include "nvm_inline.h"
#include "unity.h"

#define UNLOCK_KEY (1U)
#define UPDATE_KEY (2U)
#define LENGTH (8U)
#define SMALL_FRAME (32U)
#define UPDATE_FRAME (48U)

enum
{
    A_CMD,
    A_START,
    A_CHALLENGE,
    B_CMD,
    B_START,
    B_CHALLENGE,
    UPDATE,
    STATUS,
    MESSAGES
};

#define MESSAGE(text, id, tx, part, first)                                                                   \
    {.name = (text),                                                                                         \
     .canId = (id),                                                                                          \
     .dataId = (id),                                                                                         \
     .keyId = UNLOCK_KEY,                                                                                    \
     .payloadLength = LENGTH,                                                                                \
     .isTx = (tx),                                                                                           \
     .role = (part),                                                                                         \
     .commandIndex = (first),                                                                                \
     .startIndex = (first) + 1U,                                                                             \
     .challengeIndex = (first) + 2U,                                                                         \
     .timeoutTicks = 20U}

const char *const Bsw_EcuName = "test";
const uint32_t Bsw_TickMs = 10U;
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {
    MESSAGE("A_CMD", 0x120U, true, BSW_ROLE_COMMAND, 0U),
    MESSAGE("A_START", 0x121U, true, BSW_ROLE_START, 0U),
    MESSAGE("A_CHALLENGE", 0x122U, false, BSW_ROLE_CHALLENGE, 0U),
    MESSAGE("B_CMD", 0x120U, false, BSW_ROLE_COMMAND, 3U),
    MESSAGE("B_START", 0x121U, false, BSW_ROLE_START, 3U),
    MESSAGE("B_CHALLENGE", 0x122U, true, BSW_ROLE_CHALLENGE, 3U),
    {.name = "UPDATE",
     .canId = 0x130U,
     .dataId = 0x130U,
     .keyId = UPDATE_KEY,
     .payloadLength = KEYM_UPDATE_LENGTH,
     .isTx = false,
     .role = BSW_ROLE_KEY_UPDATE,
     .targetKeyId = UNLOCK_KEY,
     .statusIndex = STATUS},
    {.name = "STATUS",
     .canId = 0x132U,
     .dataId = 0x132U,
     .keyId = UNLOCK_KEY,
     .payloadLength = KEYM_STATUS_LENGTH,
     .isTx = true,
     .role = BSW_ROLE_PLAIN},
};
const uint8_t Bsw_MessageCount = MESSAGES;

static const uint8_t Unlock[LENGTH] = {1U};
static uint8_t OldKey[CSM_KEY_LENGTH];
static uint8_t NewKey[CSM_KEY_LENGTH];
static uint8_t UpdateKey[CSM_KEY_LENGTH];

static uint8_t Stored[CSM_KEY_LENGTH]; /* 不揮発メモリーの中の解錠用の鍵 */
static uint32_t KeyWrites;
static Std_ReturnType KeyWriteResult;
static uint8_t Sent[SMALL_FRAME]; /* 最後に送ったフレーム */
static uint32_t SentId;
static uint32_t Transmits;
static Std_ReturnType TransmitResult;
static uint32_t Deliveries;
static char Events[256]; /* 起きた順に、空白で区切って並べる */
static uint64_t NextCounter;

uint32_t Os_GetTick(void)
{
    return 0U;
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    TEST_ASSERT_EQUAL_UINT8(SMALL_FRAME, length);
    if (TransmitResult == E_OK)
    {
        (void)memcpy(Sent, data, length);
        SentId = canId;
        Transmits++;
    }
    return TransmitResult;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    TEST_ASSERT_EQUAL_UINT8(B_CMD, messageIndex); /* 鍵の更新は、RTE に渡さない（SWC は鍵を知らない） */
    TEST_ASSERT_EQUAL_UINT8_ARRAY(Unlock, payload, LENGTH);
    Deliveries++;
    return E_OK;
}

void Dem_Report(const char *event, const char *source)
{
    (void)source;
    (void)strncat(Events, event, sizeof(Events) - strlen(Events) - 1U);
    (void)strncat(Events, " ", sizeof(Events) - strlen(Events) - 1U);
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
    return E_OK;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    (void)memcpy(key, (keyId == UNLOCK_KEY) ? Stored : UpdateKey, CSM_KEY_LENGTH);
    return E_OK;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    TEST_ASSERT_EQUAL_UINT8(UNLOCK_KEY, keyId);
    KeyWrites++;
    if (KeyWriteResult == E_OK)
    {
        (void)memcpy(Stored, key, CSM_KEY_LENGTH);
    }
    return KeyWriteResult;
}

void setUp(void)
{
    (void)memset(OldKey, 0x11, sizeof(OldKey));
    (void)memset(NewKey, 0x22, sizeof(NewKey));
    (void)memset(UpdateKey, 0x33, sizeof(UpdateKey));
    (void)memcpy(Stored, OldKey, sizeof(Stored));
    KeyWrites = 0U;
    KeyWriteResult = E_OK;
    (void)memset(Sent, 0, sizeof(Sent));
    SentId = 0U;
    Transmits = 0U;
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

/* ---- 仕様の「形」の表から作る、フレームの組み立てと読み取り ---- */

static void NonceAndAad(uint32_t id, const uint8_t *counter, uint8_t *nonce, uint8_t *aad)
{
    const uint8_t head[6] = {0U, 0U, (uint8_t)(id >> 8U), (uint8_t)id, (uint8_t)(id >> 8U), (uint8_t)id};

    (void)memset(nonce, 0, CSM_NONCE_LENGTH);
    nonce[0] = (uint8_t)(id >> 8U);
    nonce[1] = (uint8_t)id;
    (void)memcpy(&nonce[4], counter, 8U);
    (void)memcpy(aad, head, sizeof(head));
}

static void Craft(uint8_t *frame, uint32_t id, const uint8_t *key, const uint8_t *payload, uint32_t length,
                  const uint8_t *challenge)
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[14];
    const Csm_AeadInput in = {.nonce = nonce,
                              .aad = aad,
                              .aadLength = (challenge != NULL) ? 14U : 6U,
                              .input = payload,
                              .inputLength = length};
    const Csm_AeadOutput out = {.data = &frame[8], .tag = &frame[8U + length]};

    for (uint32_t i = 0U; i < 8U; i++)
    {
        frame[7U - i] = (uint8_t)(NextCounter >> (8U * i));
    }
    NextCounter++;
    NonceAndAad(id, frame, nonce, aad);
    if (challenge != NULL)
    {
        (void)memcpy(&aad[6], challenge, LENGTH);
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, Crypto_Encrypt(key, &in, &out));
}

static Std_ReturnType ReadSent(uint32_t id, const uint8_t *key, uint8_t *payload)
{
    uint8_t nonce[CSM_NONCE_LENGTH];
    uint8_t aad[14];
    const Csm_AeadInput in = {.nonce = nonce,
                              .aad = aad,
                              .aadLength = 6U,
                              .input = &Sent[8],
                              .inputLength = LENGTH,
                              .tag = &Sent[16]};

    TEST_ASSERT_EQUAL_HEX32(id, SentId);
    NonceAndAad(id, Sent, nonce, aad);
    return Crypto_Decrypt(key, &in, payload);
}

static void MakePayload(uint8_t *payload, uint8_t keyId, const uint8_t *key)
{
    (void)memset(payload, 0, KEYM_UPDATE_LENGTH);
    payload[0] = keyId;
    (void)memcpy(&payload[8], key, CSM_KEY_LENGTH);
}

static void SendUpdate(const uint8_t *payload)
{
    uint8_t frame[UPDATE_FRAME];

    Craft(frame, 0x130U, UpdateKey, payload, KEYM_UPDATE_LENGTH, NULL);
    SecPdu_RxIndication(0x130U, frame, UPDATE_FRAME);
}

static void Update(void)
{
    uint8_t payload[KEYM_UPDATE_LENGTH];

    MakePayload(payload, UNLOCK_KEY, NewKey);
    SendUpdate(payload);
}

/* 開始の合図を送り、返ってきた問いを読む */
static void RequestChallenge(const uint8_t *key, uint8_t *challenge)
{
    static const uint8_t zero[LENGTH] = {0U};
    uint8_t frame[SMALL_FRAME];

    Craft(frame, 0x121U, key, zero, LENGTH, NULL);
    SecPdu_RxIndication(0x121U, frame, SMALL_FRAME);
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSent(0x122U, key, challenge));
}

static void Command(const uint8_t *key, const uint8_t *challenge)
{
    uint8_t frame[SMALL_FRAME];

    Craft(frame, 0x120U, key, Unlock, LENGTH, challenge);
    SecPdu_RxIndication(0x120U, frame, SMALL_FRAME);
}

static void AssertUnlocksWith(const uint8_t *key)
{
    uint8_t challenge[LENGTH];
    const uint32_t before = Deliveries;

    RequestChallenge(key, challenge);
    Command(key, challenge);
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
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
    uint8_t challenge[LENGTH];

    Update();
    RequestChallenge(NewKey, challenge);
    Command(OldKey, challenge);
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED AUTH_FAILED ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    Command(NewKey, challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

static void SWR033_update_cancels_challenge_and_request(void)
{
    static const uint8_t value[LENGTH] = {9U};
    uint8_t challenge[LENGTH];
    uint8_t frame[SMALL_FRAME];
    uint32_t transmits;

    RequestChallenge(OldKey, challenge);
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Transmit(A_CMD, Unlock));
    Update();
    transmits = Transmits;
    Command(NewKey, challenge);
    Craft(frame, 0x122U, NewKey, value, LENGTH, NULL);
    SecPdu_RxIndication(0x122U, frame, SMALL_FRAME);
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED CHALLENGE_MISSING CHALLENGE_UNEXPECTED ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    TEST_ASSERT_EQUAL_UINT32(transmits, Transmits);
    AssertUnlocksWith(NewKey);
}

static void AssertRejectedPayload(const uint8_t *payload)
{
    uint8_t challenge[LENGTH];
    const uint32_t before = Deliveries;

    Events[0] = '\0';
    RequestChallenge(OldKey, challenge);
    SendUpdate(payload);
    TEST_ASSERT_EQUAL_STRING("PAYLOAD_INVALID ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, KeyWrites);
    TEST_ASSERT_EQUAL_HEX32(0x122U, SentId); /* 返事を送っていない */
    Command(OldKey, challenge);              /* 前の鍵も、前の問いも、そのまま使える */
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
}

static void SWR030_undefined_payload_changes_nothing(void)
{
    static const uint8_t wrongIds[] = {0U, UPDATE_KEY, 3U, 255U};
    uint8_t payload[KEYM_UPDATE_LENGTH];

    for (uint32_t i = 0U; i < sizeof(wrongIds); i++)
    {
        MakePayload(payload, wrongIds[i], NewKey);
        AssertRejectedPayload(payload);
    }
    for (uint32_t i = 1U; i < 8U; i++)
    {
        MakePayload(payload, UNLOCK_KEY, NewKey);
        payload[i] = 0x80U;
        AssertRejectedPayload(payload);
    }
    MakePayload(payload, UNLOCK_KEY, UpdateKey); /* 用途の違う鍵を、同じ値にしない */
    AssertRejectedPayload(payload);
    Update();
    AssertUnlocksWith(NewKey);
}

/* 1バイトだけ違う鍵は、同じ値ではない */
static void SWR030_almost_equal_to_update_key_is_accepted(void)
{
    for (uint32_t i = 0U; i < CSM_KEY_LENGTH; i++)
    {
        (void)memcpy(NewKey, UpdateKey, CSM_KEY_LENGTH);
        NewKey[i] ^= 0x01U;
        Update();
        AssertUnlocksWith(NewKey);
    }
}

static void SWR031_store_failure_keeps_old_key(void)
{
    uint8_t challenge[LENGTH];

    KeyWriteResult = E_NOT_OK;
    RequestChallenge(OldKey, challenge);
    Update();
    TEST_ASSERT_EQUAL_STRING("KEY_STORE_FAILED ", Events);
    TEST_ASSERT_EQUAL_UINT32(1U, KeyWrites);
    TEST_ASSERT_EQUAL_HEX32(0x122U, SentId); /* 返事を送っていない */
    Command(OldKey, challenge);
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    KeyWriteResult = E_OK;
    Update();
    AssertUnlocksWith(NewKey);
}

static void SWR034_status_carries_counter_under_new_key(void)
{
    static const uint8_t expected[LENGTH] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U};
    uint8_t payload[LENGTH] = {0};

    NextCounter = 0x0102030405060708U;
    Update();
    TEST_ASSERT_EQUAL_UINT32(1U, Transmits);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, ReadSent(0x132U, OldKey, payload));
    TEST_ASSERT_EQUAL_UINT8(E_OK, ReadSent(0x132U, NewKey, payload));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, payload, LENGTH);
}

static void SWR034_status_failure_does_not_undo(void)
{
    TransmitResult = E_NOT_OK;
    Update();
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED TX_FAILED ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
    TransmitResult = E_OK;
    AssertUnlocksWith(NewKey);
    Update(); /* 同じ鍵でもう一度。道具が送り直した場合 */
    TEST_ASSERT_EQUAL_HEX32(0x132U, SentId);
    AssertUnlocksWith(NewKey);
}

static void AssertDenied(const char *event)
{
    uint8_t challenge[LENGTH];
    uint8_t payload[KEYM_UPDATE_LENGTH];
    const uint32_t before = Deliveries;

    Events[0] = '\0';
    RequestChallenge(OldKey, challenge);
    Update();
    TEST_ASSERT_EQUAL_STRING(event, Events); /* 理由は1つだけ */
    TEST_ASSERT_EQUAL_UINT32(0U, KeyWrites);
    TEST_ASSERT_EQUAL_HEX32(0x122U, SentId); /* 返事を送っていない */
    Command(OldKey, challenge);              /* 前の鍵も、前の問いも、そのまま使える */
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Deliveries);
    /* E_NOT_OK を返すと、SecPdu が「中身の誤り」も記録してしまう */
    MakePayload(payload, UNLOCK_KEY, NewKey);
    TEST_ASSERT_EQUAL_UINT8(E_OK, KeyM_OnUpdate(UPDATE, NextCounter, payload));
    TEST_ASSERT_EQUAL_UINT32(0U, KeyWrites);
}

static void SWR036_updates_only_when_stopped(void)
{
    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    AssertDenied("KEY_UPDATE_DENIED_MOVING ");
    BswM_SetVehicleMotion(BSWM_MOTION_UNKNOWN);
    AssertDenied("KEY_UPDATE_DENIED_SPEED_UNKNOWN ");
    BswM_Init(); /* 起動の直後 */
    AssertDenied("KEY_UPDATE_DENIED_SPEED_UNKNOWN ");
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Update();
    AssertUnlocksWith(NewKey);
}

/* 中身が決まりと違うときは、走行中でも、中身の誤りとして断る */
static void SWR036_payload_is_checked_first(void)
{
    uint8_t payload[KEYM_UPDATE_LENGTH];

    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    MakePayload(payload, UPDATE_KEY, NewKey);
    AssertRejectedPayload(payload);
}

int main(void)
{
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
    return UNITY_END();
}

/* 守られたフレームの単体テスト。送ったフレームを取り、変えたり、もう一度入れたりする。
 * 暗号は本物（wolfSSL）、不揮発メモリーと CAN は差し替える */
#include <string.h>

#include <stddef.h>

#include "Bsw_Cfg.h"
#include "CanIf.h"
#include "Csm.h"
#include "Csm_Types.h"
#include "Dem.h"
#include "NvM.h"
#include "Os.h"
#include "Rte_Cbk.h"
#include "SecPdu.h"
#include "Std_Types.h"
#include "unity.h"

#define TX (0U)
#define RX (1U)
#define PAYLOAD_LENGTH (8U)
#define FRAME_LENGTH (32U)
#define CAN_ID (0x120U)
#define DATA_ID (0x0120U)
/* フレームの中の位置。前の8バイトはカウンター（docs/standard/02-requirements.md） */
#define PAYLOAD_AT (8U)
#define COUNTER_LOW_AT (7U) /* カウンターのいちばん下のバイト */
#define RESERVE (1024U)     /* 送り手がまとめて予約する数（SWR-014）。設定から読まずに書く */
#define NO_KEY (9U)         /* 設定にない鍵の番号 */
#define FILL (0xA5)         /* 書き換わっていないことを見る印 */

const Bsw_EcuConfig Bsw_Ecu = {
    .name = "test", .tickMs = 10U, .holdLimitTicks = 200U / 10U, .messageCount = 2U};
const Bsw_MessageConfig Bsw_Messages[2] = {
    {.name = "Tx",
     .canId = CAN_ID,
     .dataId = DATA_ID,
     .keyId = 1U,
     .payloadLength = PAYLOAD_LENGTH,
     .isTx = true},
    {.name = "Rx",
     .canId = CAN_ID,
     .dataId = DATA_ID,
     .keyId = 1U,
     .payloadLength = PAYLOAD_LENGTH,
     .isTx = false},
};

static uint8_t Sent[SECPDU_MAX_FRAME];
static uint8_t SentLength;
static uint32_t Transmits;
static uint32_t Deliveries;
static uint8_t Delivered[PAYLOAD_LENGTH];
static const char *LastEvent;
static uint32_t ReadCalls;
static Std_ReturnType ReadResult[2];
static uint64_t ReadValue[2];
static Std_ReturnType WriteResult;
static uint64_t LastWritten;
static uint64_t Reserved; /* 送り手の予約（保存した値のうち、いちばん大きいもの） */
static uint32_t Writes;
static Std_ReturnType KeyResult = E_OK;

static const uint8_t UnlockPayload[PAYLOAD_LENGTH] = {1U};

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    TEST_ASSERT_EQUAL_HEX32(CAN_ID, canId);
    (void)memcpy(Sent, data, length);
    SentLength = length;
    Transmits++;
    return E_OK;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    TEST_ASSERT_EQUAL_UINT8(1U, messageIndex);
    (void)memcpy(Delivered, payload, sizeof(Delivered));
    Deliveries++;
    return E_OK;
}

void Dem_Report(const char *event, const char *source)
{
    (void)source;
    LastEvent = event;
}

/* 問いを使わないメッセージだけなので、時計は進めない */
uint32_t Os_GetTick(void)
{
    return 0U;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    const uint32_t i = ReadCalls % 2U; /* 0：送り手の分、1：受け手の分 */

    (void)blockId;
    ReadCalls++;
    *value = ReadValue[i];
    return ReadResult[i];
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    (void)blockId;
    Writes++;
    if (WriteResult == E_OK)
    {
        LastWritten = value;
        Reserved = (value > Reserved) ? value : Reserved;
    }
    return WriteResult;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    (void)memset(key, keyId, CSM_KEY_LENGTH);
    return KeyResult;
}

/* 鍵の更新は test_keym.c で見る。ここでは呼ばれない */
Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    (void)keyId;
    (void)key;
    return E_NOT_OK;
}

static void Restart(void)
{
    ReadCalls = 0U;
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Init());
}

static void Receive(void)
{
    LastEvent = "";
    SecPdu_RxIndication(CAN_ID, Sent, SentLength);
}

static void Send(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Transmit(TX, UnlockPayload));
}

void setUp(void)
{
    (void)memset(Sent, 0, sizeof(Sent));
    SentLength = 0U;
    Transmits = 0U;
    Deliveries = 0U;
    LastEvent = "";
    ReadResult[0] = E_NO_DATA;
    ReadResult[1] = E_NO_DATA;
    ReadValue[0] = 0U;
    ReadValue[1] = 0U;
    WriteResult = E_OK;
    LastWritten = 0U;
    Reserved = 0U;
    Writes = 0U;
    Restart();
}

void tearDown(void)
{
}

static void SWR010_valid_frame_is_delivered(void)
{
    Send();
    TEST_ASSERT_EQUAL_UINT8(FRAME_LENGTH, SentLength);
    Receive();
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(UnlockPayload, Delivered, PAYLOAD_LENGTH);
}

static void SWR010_payload_is_encrypted_and_differs_each_time(void)
{
    uint8_t first[FRAME_LENGTH];

    Send();
    (void)memcpy(first, Sent, sizeof(first));
    TEST_ASSERT_FALSE(memcmp(&first[PAYLOAD_AT], UnlockPayload, PAYLOAD_LENGTH) == 0);
    Send();
    TEST_ASSERT_FALSE(memcmp(&first[PAYLOAD_AT], &Sent[PAYLOAD_AT], PAYLOAD_LENGTH) == 0);
}

static void SWR011_every_flipped_bit_is_rejected(void)
{
    uint8_t original[FRAME_LENGTH];

    Send();
    (void)memcpy(original, Sent, sizeof(original));
    for (uint32_t bit = 0U; bit < (FRAME_LENGTH * 8U); bit++)
    {
        (void)memcpy(Sent, original, sizeof(original));
        Sent[bit / 8U] ^= (uint8_t)(1U << (bit % 8U));
        Receive();
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, Deliveries, "flipped bit was accepted");
    }
    /* 偽のフレームのあとでも、正規のフレームは通る（カウンターを進めていない） */
    (void)memcpy(Sent, original, sizeof(original));
    Receive();
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

static void SWR012_replay_is_rejected(void)
{
    Send();
    Receive();
    Receive();
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    TEST_ASSERT_EQUAL_STRING("FRESHNESS_FAILED", LastEvent);
}

static void SWR012_older_frame_is_rejected_after_newer_one(void)
{
    uint8_t older[FRAME_LENGTH];

    Send();
    (void)memcpy(older, Sent, sizeof(older));
    Send();
    Receive();
    (void)memcpy(Sent, older, sizeof(older));
    Receive();
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

static void SWR013_replay_is_rejected_after_receiver_restart(void)
{
    Send();
    Receive();
    TEST_ASSERT_EQUAL_UINT64(1U, LastWritten);
    ReadResult[1] = E_OK;
    ReadValue[1] = LastWritten;
    Restart();
    Receive();
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
}

static void SWR013_not_delivered_when_counter_cannot_be_stored(void)
{
    Send();
    WriteResult = E_NOT_OK;
    Receive();
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED", LastEvent);
}

static void SWR013_does_not_start_with_broken_counter(void)
{
    ReadResult[1] = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Init());
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(TX, UnlockPayload));
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
}

/* 起動に失敗したあとに届いた正しいフレームも、渡さない・カウンターを保存しない */
static void SWR013_does_not_receive_before_start(void)
{
    Send();
    ReadResult[1] = E_NOT_OK;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Init());
    Writes = 0U;
    Receive();
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    TEST_ASSERT_EQUAL_UINT32(0U, Writes);
    ReadResult[1] = E_NO_DATA;
    Restart();
    Receive();
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries); /* 断ったのは、起動していなかったから */
}

/* 知らない番号・受信だけのメッセージは送らない。カウンターも使わない */
static void SWR014_does_not_send_unknown_or_receive_only_message(void)
{
    const uint8_t wrong[] = {RX, 2U, UINT8_MAX};
    const uint32_t before = Writes;

    for (uint32_t i = 0U; i < sizeof(wrong); i++)
    {
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(wrong[i], UnlockPayload));
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Send(wrong[i], UnlockPayload, NULL));
    }
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
    TEST_ASSERT_EQUAL_UINT32(before, Writes);
    Send();
    TEST_ASSERT_EQUAL_UINT32(1U, Transmits);
}

/* 読み込んでいない鍵の番号では、暗号化も復号も失敗し、出力に何も書かない。「同じ値」とも答えない */
static void SWR010_unknown_key_is_never_used(void)
{
    const uint8_t zero[CSM_KEY_LENGTH] = {0};
    uint8_t untouched[CSM_KEY_LENGTH];
    uint8_t output[CSM_KEY_LENGTH];
    uint8_t tag[SECPDU_TAG_LENGTH];
    const Csm_AeadInput in = {.nonce = zero,
                              .aad = zero,
                              .aadLength = 6U,
                              .input = UnlockPayload,
                              .inputLength = PAYLOAD_LENGTH,
                              .tag = zero};
    const Csm_AeadOutput out = {.data = output, .tag = tag};

    (void)memset(untouched, FILL, sizeof(untouched));
    (void)memset(output, FILL, sizeof(output));
    (void)memset(tag, FILL, sizeof(tag));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_AeadEncrypt(NO_KEY, in, out));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_AeadDecrypt(NO_KEY, in, output));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(untouched, output, sizeof(output));
    TEST_ASSERT_EQUAL_UINT8_ARRAY(untouched, tag, sizeof(tag));
    TEST_ASSERT_FALSE(Csm_IsKeyEqual(NO_KEY, zero));
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_KeyUpdate(NO_KEY, zero));
}

/* 暗号化できなかったものを、そのまま CAN に流さない。同じカウンターも、もう使わない */
static void SWR010_does_not_send_when_encryption_fails(void)
{
    KeyResult = E_NOT_OK; /* 鍵が1つもない状態にする */
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, Csm_Init());
    KeyResult = E_OK;
    LastEvent = "";
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(TX, UnlockPayload));
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
    TEST_ASSERT_EQUAL_STRING("TX_FAILED", LastEvent);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    Send();
    TEST_ASSERT_EQUAL_HEX8(0x02U, Sent[COUNTER_LOW_AT]);
}

static void SWR014_sender_never_reuses_counter_after_restart(void)
{
    Send();
    TEST_ASSERT_EQUAL_UINT64(RESERVE, Reserved); /* 送る前に、先の分まで保存している */
    ReadResult[0] = E_OK;
    ReadValue[0] = Reserved;
    Restart();
    Send();
    TEST_ASSERT_EQUAL_HEX8(0x04U, Sent[COUNTER_LOW_AT - 1U]); /* 1025 = 0x0401 */
    TEST_ASSERT_EQUAL_HEX8(0x01U, Sent[COUNTER_LOW_AT]);
}

/* 残りが半分になったら、使い切る前に次を予約する */
static void SWR014_reserves_again_when_half_is_used(void)
{
    const uint32_t before = Writes;

    for (uint32_t i = 0U; i < (RESERVE / 2U); i++)
    {
        Send();
    }
    TEST_ASSERT_EQUAL_UINT32(before, Writes);
    Send();
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Writes);
    TEST_ASSERT_EQUAL_UINT64(RESERVE + (RESERVE / 2U), Reserved);
}

static void SWR014_does_not_send_beyond_failed_reservation(void)
{
    WriteResult = E_NOT_OK;
    for (uint32_t i = 0U; i < RESERVE; i++)
    {
        Send();
    }
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(TX, UnlockPayload));
    TEST_ASSERT_EQUAL_UINT32(RESERVE, Transmits);
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED", LastEvent);
}

/* 予約の計算が一周すると、小さな値を保存し、再起動のあとに同じ値を使う。保存も書き換えない */
static void SWR014_does_not_send_when_counter_is_exhausted(void)
{
    static const uint64_t values[] = {UINT64_MAX - (RESERVE - 1U), UINT64_MAX - 10U, UINT64_MAX};

    for (uint32_t i = 0U; i < (sizeof(values) / sizeof(values[0])); i++)
    {
        uint32_t before;

        ReadResult[0] = E_OK;
        ReadValue[0] = values[i];
        Restart();
        before = Writes;
        LastEvent = "";
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(TX, UnlockPayload));
        TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
        TEST_ASSERT_EQUAL_UINT32(before, Writes);
        TEST_ASSERT_EQUAL_STRING("COUNTER_EXHAUSTED", LastEvent);
    }
}

static void SWR015_wrong_lengths_are_rejected(void)
{
    Send();
    for (uint32_t length = 0U; length <= 64U; length++)
    {
        if (length != FRAME_LENGTH)
        {
            SecPdu_RxIndication(CAN_ID, Sent, (uint8_t)length);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    TEST_ASSERT_EQUAL_STRING("LENGTH_INVALID", LastEvent);
}

static void SWR015_other_can_id_is_ignored(void)
{
    Send();
    SecPdu_RxIndication(CAN_ID + 1U, Sent, SentLength);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR010_valid_frame_is_delivered);
    RUN_TEST(SWR010_payload_is_encrypted_and_differs_each_time);
    RUN_TEST(SWR011_every_flipped_bit_is_rejected);
    RUN_TEST(SWR012_replay_is_rejected);
    RUN_TEST(SWR012_older_frame_is_rejected_after_newer_one);
    RUN_TEST(SWR013_replay_is_rejected_after_receiver_restart);
    RUN_TEST(SWR013_not_delivered_when_counter_cannot_be_stored);
    RUN_TEST(SWR013_does_not_start_with_broken_counter);
    RUN_TEST(SWR013_does_not_receive_before_start);
    RUN_TEST(SWR014_does_not_send_unknown_or_receive_only_message);
    RUN_TEST(SWR010_unknown_key_is_never_used);
    RUN_TEST(SWR010_does_not_send_when_encryption_fails);
    RUN_TEST(SWR014_sender_never_reuses_counter_after_restart);
    RUN_TEST(SWR014_reserves_again_when_half_is_used);
    RUN_TEST(SWR014_does_not_send_beyond_failed_reservation);
    RUN_TEST(SWR014_does_not_send_when_counter_is_exhausted);
    RUN_TEST(SWR015_wrong_lengths_are_rejected);
    RUN_TEST(SWR015_other_can_id_is_ignored);
    return UNITY_END();
}

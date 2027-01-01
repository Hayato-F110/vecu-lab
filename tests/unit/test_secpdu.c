/* 守られたフレームの単体テスト。送ったフレームを取り、変えたり、もう一度入れたりする。
 * 暗号は本物（wolfSSL）、不揮発メモリーと CAN は差し替える */
#include <stddef.h>
#include <string.h>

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
#include "count.h"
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
#define HALF_RESERVE (512U) /* 予約の半分 */
#define WRONG_INDEXES (3U)  /* 送れない番号の、見本の数 */
#define LAST_COUNTERS (3U)  /* 使い切る手前のカウンターの、見本の数 */
#define CAN_FD_LENGTH (64U)
#define LENGTHS (65U) /* 0〜CAN_FD_LENGTH の、長さの数 */

static void Restart(void);
static void Receive(void);
static void Send(void);
static void SWR010_valid_frame_is_delivered(void);
static void SWR010_payload_is_encrypted_and_differs_each_time(void);
static void SWR011_every_flipped_bit_is_rejected(void);
static void SWR012_replay_is_rejected(void);
static void SWR012_older_frame_is_rejected_after_newer_one(void);
static void SWR013_replay_is_rejected_after_receiver_restart(void);
static void SWR013_not_delivered_when_counter_cannot_be_stored(void);
static void SWR013_does_not_start_with_broken_counter(void);
static void SWR013_does_not_receive_before_start(void);
static void SWR014_does_not_send_unknown_or_receive_only_message(void);
static void SWR010_does_not_send_when_encryption_fails(void);
static void SWR014_sender_never_reuses_counter_after_restart(void);
static void SWR014_reserves_again_when_half_is_used(void);
static void SWR014_does_not_send_beyond_failed_reservation(void);
static void SWR014_does_not_send_when_counter_is_exhausted(void);
static void SWR015_wrong_lengths_are_rejected(void);
static void SWR015_other_can_id_is_ignored(void);

const Bsw_EcuConfig Bsw_Ecu = {.name = "test", .tickMs = 10U, .holdLimitTicks = 20U, .messageCount = 2U};
const Bsw_MessageConfig Bsw_Messages[2] = {
    {.name = "Tx",
     .canId = CAN_ID,
     .dataId = DATA_ID,
     .keyId = 1U,
     .payloadLength = PAYLOAD_LENGTH,
     .isTx = TRUE},
    {.name = "Rx",
     .canId = CAN_ID,
     .dataId = DATA_ID,
     .keyId = 1U,
     .payloadLength = PAYLOAD_LENGTH,
     .isTx = FALSE},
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
static Std_ReturnType KeyResult;

static const uint8_t UnlockPayload[PAYLOAD_LENGTH] = {1U};

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    Std_ReturnType result;

    TEST_ASSERT_NOT_NULL(data);
    TEST_ASSERT_EQUAL_HEX32(CAN_ID, canId);
    TEST_ASSERT_LESS_OR_EQUAL_UINT8(SECPDU_MAX_FRAME, length);
    (void)memcpy(Sent, data, length);
    SentLength = length;
    Count_Up(&Transmits);
    result = E_OK;
    return result;
}

void Rte_OnMessageLost(uint8_t messageIndex)
{
    (void)messageIndex;
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    Std_ReturnType result;

    TEST_ASSERT_EQUAL_UINT8(1U, messageIndex);
    TEST_ASSERT_NOT_NULL(payload);
    (void)memcpy(Delivered, payload, PAYLOAD_LENGTH);
    Count_Up(&Deliveries);
    result = E_OK;
    return result;
}

void Dem_Report(const char *event, const char *source)
{
    TEST_ASSERT_NOT_NULL(event);
    (void)source;
    LastEvent = event;
}

/* 問いを使わないメッセージだけなので、時計は進めない */
uint32_t Os_GetTick(void)
{
    uint32_t tick;

    tick = 0U;
    return tick;
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    Std_ReturnType result;
    uint32_t i; /* 0：送り手の分、1：受け手の分 */

    TEST_ASSERT_NOT_NULL(value);
    i = ReadCalls & 1U;
    (void)blockId;
    Count_Up(&ReadCalls);
    *value = ReadValue[i];
    result = ReadResult[i];
    return result;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    (void)blockId;
    Count_Up(&Writes);
    if (WriteResult == E_OK)
    {
        LastWritten = value;
        if (value > Reserved)
        {
            Reserved = value;
        }
        else
        {
            /* 受け手のカウンター。送り手の予約より小さい */
        }
    }
    else
    {
        /* 保存の失敗。前の値のまま */
    }
    return WriteResult;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    TEST_ASSERT_NOT_NULL(key);
    (void)memset(key, keyId, CSM_KEY_LENGTH);
    return KeyResult;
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
    explicit_bzero(Sent, SECPDU_MAX_FRAME);
    SentLength = 0U;
    Transmits = 0U;
    Deliveries = 0U;
    LastEvent = "";
    ReadResult[0] = E_NO_DATA;
    ReadResult[1] = E_NO_DATA;
    ReadValue[0] = 0U;
    ReadValue[1] = 0U;
    WriteResult = E_OK;
    KeyResult = E_OK;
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
    static uint8_t first[FRAME_LENGTH];
    int difference;

    Send();
    (void)memcpy(first, Sent, FRAME_LENGTH);
    difference = memcmp(&first[PAYLOAD_AT], UnlockPayload, PAYLOAD_LENGTH);
    TEST_ASSERT_NOT_EQUAL_INT(0, difference);
    Send();
    difference = memcmp(&first[PAYLOAD_AT], &Sent[PAYLOAD_AT], PAYLOAD_LENGTH);
    TEST_ASSERT_NOT_EQUAL_INT(0, difference);
    explicit_bzero(first, FRAME_LENGTH);
}

static void SWR011_every_flipped_bit_is_rejected(void)
{
    uint32_t i;
    uint32_t place;
    uint32_t bit;

    Send();
    for (i = 0U; i < FRAME_LENGTH; i++)
    {
        for (place = 0U; place < BITS_PER_BYTE; place++)
        {
            bit = 1U << place;
            Sent[i] ^= (uint8_t)bit;
            Receive();
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0U, Deliveries, "flipped bit was accepted");
            Sent[i] ^= (uint8_t)bit; /* 元に戻す */
        }
    }
    /* 偽のフレームのあとでも、正規のフレームは通る（カウンターを進めていない） */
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
    static uint8_t older[FRAME_LENGTH];

    Send();
    (void)memcpy(older, Sent, FRAME_LENGTH);
    Send();
    Receive();
    (void)memcpy(Sent, older, FRAME_LENGTH);
    Receive();
    TEST_ASSERT_EQUAL_UINT32(1U, Deliveries);
    explicit_bzero(older, FRAME_LENGTH);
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
    uint32_t i;
    static const uint8_t wrong[WRONG_INDEXES] = {RX, 2U, UINT8_MAX};
    uint32_t before;

    before = Writes;
    for (i = 0U; i < WRONG_INDEXES; i++)
    {
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(wrong[i], UnlockPayload));
        TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Send(wrong[i], UnlockPayload, NULL));
    }
    TEST_ASSERT_EQUAL_UINT32(0U, Transmits);
    TEST_ASSERT_EQUAL_UINT32(before, Writes);
    Send();
    TEST_ASSERT_EQUAL_UINT32(1U, Transmits);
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
    uint32_t i;
    uint32_t before;

    before = Writes;
    for (i = 0U; i < HALF_RESERVE; i++)
    {
        Send();
    }
    TEST_ASSERT_EQUAL_UINT32(before, Writes);
    Send();
    TEST_ASSERT_EQUAL_UINT32(before + 1U, Writes);
    TEST_ASSERT_EQUAL_UINT64(RESERVE + HALF_RESERVE, Reserved);
}

static void SWR014_does_not_send_beyond_failed_reservation(void)
{
    uint32_t i;

    WriteResult = E_NOT_OK;
    for (i = 0U; i < RESERVE; i++)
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
    uint32_t i;
    static const uint64_t values[LAST_COUNTERS] = {UINT64_MAX - (RESERVE - 1U), UINT64_MAX - 10U, UINT64_MAX};
    uint32_t before;

    for (i = 0U; i < LAST_COUNTERS; i++)
    {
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
    uint8_t length;

    Send();
    for (length = 0U; length < LENGTHS; length++)
    {
        if (length != FRAME_LENGTH)
        {
            SecPdu_RxIndication(CAN_ID, Sent, length);
        }
        else
        {
            /* 正しい長さ。ほかのテストで、受け入れることを確かめている */
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
    TEST_ASSERT_EQUAL_STRING("LENGTH_INVALID", LastEvent);
}

static void SWR015_other_can_id_is_ignored(void)
{
    uint32_t other;

    other = CAN_ID + 1U;
    Send();
    SecPdu_RxIndication(other, Sent, SentLength);
    TEST_ASSERT_EQUAL_UINT32(0U, Deliveries);
}

int main(void)
{
    int failed;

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
    RUN_TEST(SWR010_does_not_send_when_encryption_fails);
    RUN_TEST(SWR014_sender_never_reuses_counter_after_restart);
    RUN_TEST(SWR014_reserves_again_when_half_is_used);
    RUN_TEST(SWR014_does_not_send_beyond_failed_reservation);
    RUN_TEST(SWR014_does_not_send_when_counter_is_exhausted);
    RUN_TEST(SWR015_wrong_lengths_are_rejected);
    RUN_TEST(SWR015_other_can_id_is_ignored);
    failed = UNITY_END();
    return failed;
}

/* カウンターの保存が、あとで終わるときの単体テスト（SWR-024 と、保存に関わる
 * SWR-012〜014・021・022・033・036）。
 * 受け手（B）と送り手（A）の両方の設定を持つ。暗号は本物、時計・不揮発メモリー・CAN は差し替える。
 * 保存は、テストが Complete を呼ぶまで終わらない */
#include <string.h>

#include "Bsw.h"
#include "unity.h"

#define UNLOCK_KEY (1U)
#define UPDATE_KEY (2U)
#define SPEED_KEY (3U)
#define LENGTH (8U)
#define SMALL_FRAME (32U)
#define UPDATE_FRAME (48U)
#define LIMIT (20U) /* 200 ms */
#define RESERVE (1024U)
#ifndef TICK_MS
#define TICK_MS (10U)
#endif

enum
{
    B_CMD,
    B_START,
    B_CHALLENGE,
    UPDATE,
    SPEED,
    A_CMD,
    A_START,
    A_CHALLENGE,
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
     .timeoutTicks = LIMIT}

const char *const Bsw_EcuName = "test";
const uint32_t Bsw_TickMs = TICK_MS;
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {
    MESSAGE("CMD", 0x120U, false, BSW_ROLE_COMMAND, B_CMD),
    MESSAGE("START", 0x121U, false, BSW_ROLE_START, B_CMD),
    MESSAGE("CHALLENGE", 0x122U, true, BSW_ROLE_CHALLENGE, B_CMD),
    {.name = "UPDATE",
     .canId = 0x130U,
     .dataId = 0x130U,
     .keyId = UPDATE_KEY,
     .payloadLength = KEYM_UPDATE_LENGTH,
     .role = BSW_ROLE_KEY_UPDATE,
     .targetKeyId = UNLOCK_KEY,
     .statusIndex = B_CHALLENGE}, /* 返事の中身は見ないので、送れるメッセージなら何でもよい */
    {.name = "SPEED", .canId = 0x140U, .dataId = 0x140U, .keyId = SPEED_KEY, .payloadLength = LENGTH},
    MESSAGE("A_CMD", 0x150U, true, BSW_ROLE_COMMAND, A_CMD),
    MESSAGE("A_START", 0x151U, true, BSW_ROLE_START, A_CMD),
    MESSAGE("A_CHALLENGE", 0x152U, false, BSW_ROLE_CHALLENGE, A_CMD),
};
const uint8_t Bsw_MessageCount = MESSAGES;

static const uint8_t One[LENGTH] = {1U};
static const uint8_t Zero[LENGTH] = {0U};
static uint8_t Keys[4][CSM_KEY_LENGTH]; /* 番号ごとの鍵。解錠用の鍵は、更新で替わる */

typedef struct
{
    NvM_Status status;
    uint64_t requested;
    uint64_t stored;
    bool exists;
    bool both;
    uint32_t requests;
} Block;

static Block Blocks[MESSAGES];
static bool WriteFails;
static uint32_t Tick;
static uint8_t Sent[MESSAGES][SMALL_FRAME];
static uint32_t SentCount[MESSAGES];
static char Delivered[64]; /* 渡した順の、メッセージの頭文字 */
static char Events[512];
static uint64_t NextCounter;

static uint8_t IndexOf(uint32_t id)
{
    uint8_t found = MESSAGES;

    for (uint8_t i = 0U; i < MESSAGES; i++)
    {
        found = (Bsw_Messages[i].canId == id) ? i : found;
    }
    TEST_ASSERT_TRUE(found < MESSAGES);
    return found;
}

uint32_t Os_GetTick(void)
{
    return Tick;
}

Std_ReturnType CanIf_Transmit(uint32_t canId, const uint8_t *data, uint8_t length)
{
    const uint8_t index = IndexOf(canId);
    uint64_t counter = 0U;

    TEST_ASSERT_EQUAL_UINT8(SMALL_FRAME, length);
    for (uint32_t i = 0U; i < 8U; i++)
    {
        counter = (counter << 8U) | data[i];
    }
    /* どのテストでも、保存し終えた予約の中のカウンターでしか送らない */
    TEST_ASSERT_TRUE(counter <= Blocks[index].stored);
    (void)memcpy(Sent[index], data, length);
    SentCount[index]++;
    return E_OK;
}

/* 「分からない」にさせたことは、? で残す */
void Rte_OnMessageLost(uint8_t messageIndex)
{
    TEST_ASSERT_TRUE(messageIndex < MESSAGES);
    (void)strncat(Delivered, "?", sizeof(Delivered) - strlen(Delivered) - 1U);
}

Std_ReturnType Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload)
{
    TEST_ASSERT_EQUAL_UINT8_ARRAY(One, payload, LENGTH);
    (void)strncat(Delivered, Bsw_Messages[messageIndex].name, 1U);
    return E_OK;
}

void Dem_Report(const char *event, const char *source)
{
    (void)strncat(Events, event, sizeof(Events) - strlen(Events) - 1U);
    (void)strncat(Events, ":", sizeof(Events) - strlen(Events) - 1U);
    (void)strncat(Events, source, sizeof(Events) - strlen(Events) - 1U);
    (void)strncat(Events, " ", sizeof(Events) - strlen(Events) - 1U);
}

Std_ReturnType NvM_ReadCounter(uint16_t blockId, uint64_t *value)
{
    const Block *const block = &Blocks[IndexOf(blockId)];

    *value = block->stored;
    return block->exists ? E_OK : E_NO_DATA;
}

Std_ReturnType NvM_WriteCounter(uint16_t blockId, uint64_t value)
{
    Block *const block = &Blocks[IndexOf(blockId)];

    if (!WriteFails)
    {
        block->stored = value;
        block->exists = true;
    }
    return WriteFails ? E_NOT_OK : E_OK;
}

void NvM_RequestCounter(uint16_t blockId, uint64_t value, bool both)
{
    Block *const block = &Blocks[IndexOf(blockId)];

    TEST_ASSERT_TRUE(block->status != NVM_BUSY);
    block->status = NVM_BUSY;
    block->requested = value;
    block->both = both;
    block->requests++;
}

NvM_Status NvM_GetStatus(uint16_t blockId)
{
    return Blocks[IndexOf(blockId)].status;
}

Std_ReturnType NvM_ReadKey(uint8_t keyId, uint8_t *key)
{
    (void)memcpy(key, Keys[keyId], CSM_KEY_LENGTH);
    return E_OK;
}

Std_ReturnType NvM_WriteKey(uint8_t keyId, const uint8_t *key)
{
    (void)memcpy(Keys[keyId], key, CSM_KEY_LENGTH);
    return E_OK;
}

/* 保存を終わらせる。渡すのは、次の周期の SecPdu_MainFunction */
static void Complete(uint8_t index, bool ok)
{
    Block *const block = &Blocks[index];

    TEST_ASSERT_EQUAL_INT(NVM_BUSY, block->status);
    block->status = ok ? NVM_DONE : NVM_FAILED;
    if (ok)
    {
        block->stored = block->requested;
    }
}

static void NextTick(void)
{
    Tick++;
    SecPdu_MainFunction();
}

static void Start(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, Csm_Init());
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Init());
}

void setUp(void)
{
    (void)memset(Blocks, 0, sizeof(Blocks));
    (void)memset(SentCount, 0, sizeof(SentCount));
    for (uint32_t i = 0U; i < 4U; i++)
    {
        (void)memset(Keys[i], (int)(0x10U + i), CSM_KEY_LENGTH);
    }
    WriteFails = false;
    Tick = 100U;
    Delivered[0] = '\0';
    Events[0] = '\0';
    NextCounter = 1U;
    Start();
    BswM_Init();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
}

void tearDown(void)
{
}

typedef struct
{
    uint8_t data[UPDATE_FRAME];
    uint8_t index;
    uint8_t length;
} Frame;

/* 仕様の「形」の表から作る */
static Frame Craft(uint8_t index, const uint8_t *payload, const uint8_t *challenge)
{
    const Bsw_MessageConfig *const message = &Bsw_Messages[index];
    const uint8_t high = (uint8_t)(message->canId >> 8U);
    const uint8_t low = (uint8_t)message->canId;
    uint8_t nonce[CSM_NONCE_LENGTH] = {high, low};
    uint8_t aad[14] = {0U, 0U, high, low, high, low};
    Frame frame = {.index = index, .length = (uint8_t)(24U + message->payloadLength)};
    const Csm_AeadInput in = {.nonce = nonce,
                              .aad = aad,
                              .aadLength = (challenge != NULL) ? 14U : 6U,
                              .input = payload,
                              .inputLength = message->payloadLength};
    const Csm_AeadOutput out = {.data = &frame.data[8], .tag = &frame.data[8U + message->payloadLength]};

    for (uint32_t i = 0U; i < 8U; i++)
    {
        frame.data[7U - i] = (uint8_t)(NextCounter >> (8U * i));
    }
    NextCounter++;
    (void)memcpy(&nonce[4], frame.data, 8U);
    if (challenge != NULL)
    {
        (void)memcpy(&aad[6], challenge, LENGTH);
    }
    TEST_ASSERT_EQUAL_UINT8(E_OK, Crypto_Encrypt(Keys[message->keyId], &in, &out));
    return frame;
}

static void Receive(const Frame *frame)
{
    SecPdu_RxIndication(Bsw_Messages[frame->index].canId, frame->data, frame->length);
}

static void ReceiveNew(uint8_t index, const uint8_t *payload, const uint8_t *challenge)
{
    const Frame frame = Craft(index, payload, challenge);

    Receive(&frame);
}

/* 開始の合図を受けさせ、出てきた問いを読む */
static void IssueChallenge(uint8_t *challenge)
{
    uint8_t nonce[CSM_NONCE_LENGTH] = {0x01U, 0x22U};
    const uint8_t aad[6] = {0U, 0U, 0x01U, 0x22U, 0x01U, 0x22U};
    const Csm_AeadInput in = {.nonce = nonce,
                              .aad = aad,
                              .aadLength = 6U,
                              .input = &Sent[B_CHALLENGE][8],
                              .inputLength = LENGTH,
                              .tag = &Sent[B_CHALLENGE][16]};
    const uint32_t before = SentCount[B_CHALLENGE];

    ReceiveNew(B_START, Zero, NULL);
    Complete(B_START, true);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(before + 1U, SentCount[B_CHALLENGE]);
    (void)memcpy(&nonce[4], Sent[B_CHALLENGE], 8U);
    TEST_ASSERT_EQUAL_UINT8(E_OK, Crypto_Decrypt(Keys[UNLOCK_KEY], &in, challenge));
}

static void ReceiveCommand(void)
{
    uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(B_CMD, One, challenge);
}

static Frame CraftUpdate(void)
{
    uint8_t payload[KEYM_UPDATE_LENGTH] = {UNLOCK_KEY};

    (void)memset(&payload[8], 0x77, CSM_KEY_LENGTH);
    return Craft(UPDATE, payload, NULL);
}

static void ReceiveUpdate(void)
{
    const Frame update = CraftUpdate();

    Receive(&update);
}

/* 断ったあとに、正規の要求が通る */
static void AssertStillUnlocks(void)
{
    Delivered[0] = '\0';
    Events[0] = '\0';
    ReceiveCommand();
    Complete(B_CMD, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Delivered);
    TEST_ASSERT_EQUAL_STRING("", Events);
}

/* ---- 保存できてから渡す ---- */

static void SWR024_delivers_once_after_saved(void)
{
    ReceiveCommand();
    NextTick();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Delivered);
    Complete(B_CMD, true);
    TEST_ASSERT_EQUAL_STRING("", Delivered);
    NextTick();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Delivered);
    TEST_ASSERT_EQUAL_STRING("", Events);
    AssertStillUnlocks();
}

static void SWR013_failed_save_is_not_delivered(void)
{
    const Frame speed = Craft(SPEED, One, NULL);

    Receive(&speed);
    Complete(SPEED, false);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Delivered);
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:SPEED ", Events);
    Receive(&speed); /* カウンターは進んでいない */
    Complete(SPEED, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Delivered);
    AssertStillUnlocks();
}

/* 保存中に電源が切れると、そのフレームは渡されていない。渡されたフレームは、起動し直しても通らない */
static void SWR013_restart_before_and_after_saved(void)
{
    const Frame speed = Craft(SPEED, One, NULL);

    Receive(&speed);
    Start();
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Delivered);
    Blocks[SPEED].status = NVM_FAILED; /* 途中の保存は、電源と一緒に消えた */
    Receive(&speed);
    Complete(SPEED, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Delivered);
    Start();
    Receive(&speed);
    TEST_ASSERT_EQUAL_STRING("FRESHNESS_FAILED:SPEED ", Events);
    AssertStillUnlocks();
}

static void SWR024_frames_while_saving(void)
{
    const Frame older = Craft(SPEED, One, NULL);
    const Frame held = Craft(SPEED, One, NULL);
    Frame broken = Craft(SPEED, One, NULL);

    broken.data[20] ^= 1U;
    Receive(&held);
    Receive(&held);
    Receive(&older);
    Receive(&broken);
    TEST_ASSERT_EQUAL_STRING("FRESHNESS_FAILED:SPEED FRESHNESS_FAILED:SPEED AUTH_FAILED:SPEED ", Events);
    Events[0] = '\0';
    for (uint32_t i = 0U; i < 3U; i++)
    {
        ReceiveNew(SPEED, One, NULL);
    }
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED ", Events); /* 1回の保存につき、1回だけ記録する */
    TEST_ASSERT_EQUAL_UINT32(1U, Blocks[SPEED].requests);
    Complete(SPEED, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S?", Delivered);            /* 新しい値を捨てたので、古い値を信じさせない */
    TEST_ASSERT_EQUAL_UINT32(2U, Blocks[SPEED].requests); /* 捨てた番号も覚える */
    TEST_ASSERT_EQUAL_UINT64(NextCounter - 1U, Blocks[SPEED].requested);
    Complete(SPEED, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S?", Delivered); /* 中身は渡さない */
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED ", Events);
    Events[0] = '\0';
    ReceiveNew(SPEED, One, NULL);
    ReceiveNew(SPEED, One, NULL);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED ", Events); /* 次の保存では、また記録する */
    Complete(SPEED, true);
    NextTick();
    Complete(SPEED, true);
    NextTick();
    AssertStillUnlocks();
}

/* 設定で許すいちばん長い周期（100 ms）でも、次の周期で保存できたフレームは渡す */
static void SWR024_saved_by_next_tick_is_delivered(void)
{
    ReceiveNew(SPEED, One, NULL);
    Complete(SPEED, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Delivered);
    TEST_ASSERT_EQUAL_STRING("", Events);
}

/* 車速と同じ周期に届いた鍵の更新は、車速を渡した次の周期に渡す（SWR-036）。設定で許すどの周期でも替わる */
static void SWR024_update_after_speed_in_same_tick_is_delivered(void)
{
    ReceiveNew(SPEED, One, NULL);
    ReceiveUpdate();
    Complete(SPEED, true);
    Complete(UPDATE, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Delivered);
    TEST_ASSERT_EQUAL_STRING("", Events);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED:UPDATE ", Events);
}

static void SWR024_late_save_is_not_delivered(void)
{
    const Frame speed = Craft(SPEED, One, NULL);
    const Frame next = Craft(SPEED, One, NULL);

    Receive(&speed);
    Tick += LIMIT - 2U;
    Complete(SPEED, true);
    NextTick(); /* 190 ms */
    TEST_ASSERT_EQUAL_STRING("S", Delivered);
    Receive(&next);
    Tick += LIMIT - 1U;
    Complete(SPEED, true);
    NextTick(); /* 200 ms */
    TEST_ASSERT_EQUAL_STRING("S?", Delivered);
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Events);
    Receive(&next); /* カウンターは進んでいる */
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED FRESHNESS_FAILED:SPEED ", Events);
    AssertStillUnlocks();
}

/* 走り出した車速が間に合わなかったら、そのあとの要求より先に、前の車速を「分からない」にする */
static void SWR024_late_speed_becomes_unknown_before_next_command(void)
{
    uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One, NULL);
    Tick += 5U;
    ReceiveNew(B_CMD, One, challenge);
    Complete(B_CMD, true);
    Tick += LIMIT - 6U;
    Complete(SPEED, true);
    NextTick(); /* 車速は 200 ms、要求は 150 ms */
    TEST_ASSERT_EQUAL_STRING("?C", Delivered);
    TEST_ASSERT_EQUAL_STRING("NVM_LATE:SPEED ", Events);
}

/* ---- 届いた順 ---- */

/* 先に届いた車速（走行中かもしれない）より先に、解錠の要求を渡さない */
static void SWR024_keeps_arrival_order(void)
{
    uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One, NULL);
    ReceiveNew(B_CMD, One, challenge);
    Complete(B_CMD, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("", Delivered);
    Complete(SPEED, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("SC", Delivered);
    TEST_ASSERT_EQUAL_STRING("", Events);
}

static void SWR024_failed_save_lets_next_one_pass(void)
{
    uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(SPEED, One, NULL);
    ReceiveNew(B_CMD, One, challenge);
    Complete(B_CMD, true);
    Complete(SPEED, false);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Delivered);
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:SPEED ", Events);
}

/* 保存に失敗しても、待つ間に新しい車速を捨てたことは変わらない。前の「停車中」を信じさせない */
static void SWR024_newer_frame_dropped_before_failed_save(void)
{
    ReceiveNew(SPEED, One, NULL);
    ReceiveNew(SPEED, One, NULL);
    Complete(SPEED, false);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("?", Delivered);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:SPEED NVM_WRITE_FAILED:SPEED ", Events);
    Complete(SPEED, true);
    NextTick();
    AssertStillUnlocks();
}

/* ---- 問い ---- */

static void SWR021_challenge_is_used_when_command_arrives(void)
{
    uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveNew(B_CMD, One, challenge);
    ReceiveNew(B_CMD, One, challenge);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_MISSING:CMD ", Events);
    Complete(B_CMD, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Delivered);
    AssertStillUnlocks();
}

/* 要求の保存が終わるまで、次の開始の合図も渡さない。新しい問いを出すのは、前の要求を渡したあと */
static void SWR021_next_challenge_waits_for_command(void)
{
    uint32_t before;

    ReceiveCommand();
    before = SentCount[B_CHALLENGE];
    ReceiveNew(B_START, Zero, NULL);
    Complete(B_START, true);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(before, SentCount[B_CHALLENGE]);
    Complete(B_CMD, true);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(before + 1U, SentCount[B_CHALLENGE]);
    TEST_ASSERT_EQUAL_STRING("C", Delivered);
    AssertStillUnlocks();
}

static void Press(void)
{
    TEST_ASSERT_EQUAL_UINT8(E_OK, SecPdu_Transmit(A_CMD, One));
}

/* 時間内に届いた問いには、保存の分で 200 ms を過ぎても答える。時間切れとも記録しない */
static void SWR022_judges_time_at_arrival(void)
{
    Press();
    Tick += LIMIT - 1U;
    ReceiveNew(A_CHALLENGE, One, NULL);
    Tick += 5U;
    Challenge_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[A_CMD]);
    Complete(A_CHALLENGE, true);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[A_CMD]);
    TEST_ASSERT_EQUAL_STRING("", Events);

    Press();
    Tick += LIMIT;
    ReceiveNew(A_CHALLENGE, One, NULL);
    Complete(A_CHALLENGE, true);
    NextTick();
    Challenge_MainFunction();
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[A_CMD]);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED:A_CHALLENGE CHALLENGE_TIMEOUT:A_CMD ", Events);
}

/* 操作の前に届いた問いには、保存が操作のあとに終わっても答えない。その操作は、待ち続ける */
static void SWR022_challenge_before_press_is_not_answered(void)
{
    ReceiveNew(A_CHALLENGE, One, NULL);
    Press();
    Complete(A_CHALLENGE, true);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[A_CMD]);
    TEST_ASSERT_EQUAL_STRING("CHALLENGE_UNEXPECTED:A_CHALLENGE ", Events);
    ReceiveNew(A_CHALLENGE, One, NULL);
    Press(); /* 2回目の操作。前の操作への問いにも答えない */
    Complete(A_CHALLENGE, true);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[A_CMD]);
    ReceiveNew(A_CHALLENGE, One, NULL);
    Complete(A_CHALLENGE, true);
    NextTick();
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[A_CMD]);
}

static void SWR023_lost_challenge_times_out(void)
{
    Press();
    ReceiveNew(A_CHALLENGE, One, NULL);
    Complete(A_CHALLENGE, false);
    Tick += LIMIT;
    SecPdu_MainFunction();
    Challenge_MainFunction();
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:A_CHALLENGE CHALLENGE_TIMEOUT:A_CMD ", Events);
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[A_CMD]);
}

/* ---- 鍵の更新 ---- */

/* 前の鍵で守った要求は捨てる。車速は別の鍵なので残す */
static void SWR033_replaced_key_drops_held_frames(void)
{
    uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveUpdate();
    TEST_ASSERT_TRUE(Blocks[UPDATE].both); /* 問いのない更新は、前の値に戻さない */
    ReceiveNew(B_CMD, One, challenge);
    TEST_ASSERT_FALSE(Blocks[B_CMD].both);
    ReceiveNew(SPEED, One, NULL);
    Complete(B_CMD, true);
    Complete(SPEED, true);
    Complete(UPDATE, true);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("S", Delivered);
    TEST_ASSERT_EQUAL_STRING("KEY_UPDATED:UPDATE KEY_REPLACED:CMD ", Events);
    TEST_ASSERT_EQUAL_HEX8(0x77U, Keys[UNLOCK_KEY][0]);
    AssertStillUnlocks();
}

/* 届いた時点と、保存が終わった時点の、両方とも停車中のときだけ替える */
static void SWR036_must_be_stopped_at_arrival_and_after_save(void)
{
    static const uint8_t motions[][2] = {{BSWM_MOTION_MOVING, BSWM_MOTION_STOPPED},
                                         {BSWM_MOTION_UNKNOWN, BSWM_MOTION_STOPPED},
                                         {BSWM_MOTION_STOPPED, BSWM_MOTION_MOVING},
                                         {BSWM_MOTION_STOPPED, BSWM_MOTION_UNKNOWN}};
    static const char *const reasons[] = {
        "KEY_UPDATE_DENIED_MOVING:UPDATE ", "KEY_UPDATE_DENIED_SPEED_UNKNOWN:UPDATE ",
        "KEY_UPDATE_DENIED_MOVING:UPDATE ", "KEY_UPDATE_DENIED_SPEED_UNKNOWN:UPDATE "};

    for (uint32_t i = 0U; i < 4U; i++)
    {
        Events[0] = '\0';
        BswM_SetVehicleMotion(motions[i][0]);
        ReceiveUpdate();
        BswM_SetVehicleMotion(motions[i][1]);
        Complete(UPDATE, true);
        NextTick();
        TEST_ASSERT_EQUAL_STRING(reasons[i], Events);
        TEST_ASSERT_EQUAL_HEX8(0x11U, Keys[UNLOCK_KEY][0]);
    }
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    ReceiveUpdate();
    Complete(UPDATE, true);
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(0x77U, Keys[UNLOCK_KEY][0]);
}

/* 本物の設定の車速は、問い付きの要求（COMMAND）。ここの CMD と同じ役割なので、両方で確かめる */
static const uint8_t ToSwc[] = {SPEED, B_CMD};

static void ReceiveToSwc(uint8_t index)
{
    if (index == B_CMD)
    {
        ReceiveCommand();
    }
    else
    {
        ReceiveNew(index, One, NULL);
    }
    Delivered[0] = '\0';
    Events[0] = '\0';
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
}

/* 前の周期に届いた車速を渡した周期では、鍵の更新を渡さない。SWC が「走行中」と知らせてから決める */
static void SWR036_update_waits_for_speed_delivered_before_it(void)
{
    for (uint32_t i = 0U; i < sizeof(ToSwc); i++)
    {
        ReceiveToSwc(ToSwc[i]);
        ReceiveUpdate();
        Complete(ToSwc[i], true);
        Complete(UPDATE, true);
        NextTick();
        TEST_ASSERT_EQUAL_UINT32(1U, strlen(Delivered));
        TEST_ASSERT_EQUAL_STRING("", Events);
        BswM_SetVehicleMotion(BSWM_MOTION_MOVING); /* その周期の SWC */
        NextTick();
        TEST_ASSERT_EQUAL_STRING("KEY_UPDATE_DENIED_MOVING:UPDATE ", Events);
        TEST_ASSERT_EQUAL_HEX8(0x11U, Keys[UNLOCK_KEY][0]);
    }
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    ReceiveUpdate();
    Complete(UPDATE, true);
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(0x77U, Keys[UNLOCK_KEY][0]);
}

/* 周期の初めに車速を渡したあと、同じ周期に届いた鍵の更新が、すぐ保存できても、次の周期まで渡さない */
static void SWR036_update_arriving_in_same_tick_as_delivery_waits(void)
{
    for (uint32_t i = 0U; i < sizeof(ToSwc); i++)
    {
        ReceiveToSwc(ToSwc[i]);
        Complete(ToSwc[i], true);
        NextTick();
        TEST_ASSERT_EQUAL_UINT32(1U, strlen(Delivered));
        ReceiveUpdate();
        Complete(UPDATE, true);
        SecPdu_MainFunction(); /* 同じ周期に次のフレームが届いたときも、保存できた分を見る */
        TEST_ASSERT_EQUAL_STRING("", Events);
        TEST_ASSERT_EQUAL_HEX8(0x11U, Keys[UNLOCK_KEY][0]);
        BswM_SetVehicleMotion(BSWM_MOTION_MOVING); /* その周期の SWC */
        NextTick();
        TEST_ASSERT_EQUAL_STRING("KEY_UPDATE_DENIED_MOVING:UPDATE ", Events);
        TEST_ASSERT_EQUAL_HEX8(0x11U, Keys[UNLOCK_KEY][0]);
    }
}

/* ---- 保存を待つ間に捨てたフレーム ---- */

/* 走行中に送り直された鍵の更新を録っておき、停車してから流しても、起動し直しても通らない */
static void SWR012_update_dropped_while_saving_cannot_be_replayed(void)
{
    const Frame first = CraftUpdate();
    const Frame retry = CraftUpdate();

    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    Receive(&first);
    Receive(&retry);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:UPDATE ", Events);
    Receive(&retry); /* 最初の番号の保存中 */
    Complete(UPDATE, true);
    NextTick();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Receive(&retry); /* 捨てた番号の保存中 */
    TEST_ASSERT_TRUE(Blocks[UPDATE].both);
    Complete(UPDATE, true);
    NextTick();
    Receive(&retry);
    Start();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Receive(&retry);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:UPDATE FRESHNESS_FAILED:UPDATE KEY_UPDATE_DENIED_MOVING:UPDATE "
                             "FRESHNESS_FAILED:UPDATE FRESHNESS_FAILED:UPDATE FRESHNESS_FAILED:UPDATE ",
                             Events);
    TEST_ASSERT_EQUAL_HEX8(0x11U, Keys[UNLOCK_KEY][0]);
    ReceiveUpdate(); /* 新しい正規の更新は通る */
    Complete(UPDATE, true);
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(0x77U, Keys[UNLOCK_KEY][0]);
}

/* 捨てた番号の保存に失敗しても、動いている間は、流されたら断る */
static void SWR012_dropped_update_is_refused_even_if_not_saved(void)
{
    const Frame first = CraftUpdate();
    const Frame retry = CraftUpdate();

    BswM_SetVehicleMotion(BSWM_MOTION_MOVING);
    Receive(&first);
    Receive(&retry);
    Complete(UPDATE, true);
    NextTick();
    Complete(UPDATE, false);
    NextTick();
    BswM_SetVehicleMotion(BSWM_MOTION_STOPPED);
    Receive(&retry);
    TEST_ASSERT_EQUAL_STRING("NVM_BUSY:UPDATE KEY_UPDATE_DENIED_MOVING:UPDATE NVM_WRITE_FAILED:UPDATE "
                             "FRESHNESS_FAILED:UPDATE ",
                             Events);
    TEST_ASSERT_EQUAL_HEX8(0x11U, Keys[UNLOCK_KEY][0]);
    ReceiveUpdate();
    Complete(UPDATE, true);
    NextTick();
    TEST_ASSERT_EQUAL_HEX8(0x77U, Keys[UNLOCK_KEY][0]);
}

/* ---- 送り手の予約 ---- */

static void SWR014_reserves_at_start(void)
{
    TEST_ASSERT_EQUAL_UINT64(RESERVE, Blocks[A_START].stored);
    TEST_ASSERT_TRUE(Blocks[SPEED].exists); /* 受け手のファイルも、起動のときに作る */
    Press();
    TEST_ASSERT_EQUAL_UINT32(1U, SentCount[A_START]);
    TEST_ASSERT_EQUAL_UINT32(0U, Blocks[A_START].requests); /* 送るときは、保存を待たない */
}

static void SWR014_does_not_start_without_reservation(void)
{
    WriteFails = true;
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Init());
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, One));
    TEST_ASSERT_EQUAL_UINT32(0U, SentCount[A_START]);
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:CHALLENGE ", Events);
}

static void SWR014_next_reservation_is_made_in_advance(void)
{
    for (uint32_t i = 0U; i < (RESERVE / 2U); i++)
    {
        Press();
    }
    TEST_ASSERT_EQUAL_UINT32(0U, Blocks[A_START].requests);
    Press();
    TEST_ASSERT_EQUAL_UINT32(1U, Blocks[A_START].requests);
    TEST_ASSERT_TRUE(Blocks[A_START].both);
    TEST_ASSERT_EQUAL_UINT64((RESERVE / 2U) + RESERVE, Blocks[A_START].requested);
    Complete(A_START, true);
    for (uint32_t i = 0U; i < (RESERVE - 1U); i++)
    {
        Press();
        if (Blocks[A_START].status == NVM_BUSY)
        {
            Complete(A_START, true);
        }
    }
    TEST_ASSERT_EQUAL_UINT32((RESERVE / 2U) + RESERVE, SentCount[A_START]);
    TEST_ASSERT_EQUAL_STRING("", Events);
}

/* 次の予約の保存が終わらなければ、今の予約の終わりで止まる。起動し直しても、同じ値は使わない */
static void SWR014_stops_at_end_of_reservation(void)
{
    for (uint32_t i = 0U; i < RESERVE; i++)
    {
        Press();
    }
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, One));
    TEST_ASSERT_EQUAL_UINT32(RESERVE, SentCount[A_START]);
    TEST_ASSERT_EQUAL_STRING("NVM_WRITE_FAILED:A_START ", Events);
    Complete(A_START, false);
    TEST_ASSERT_EQUAL_UINT8(E_NOT_OK, SecPdu_Transmit(A_CMD, One)); /* もう一度頼む */
    Complete(A_START, true);
    Press();
    TEST_ASSERT_EQUAL_HEX8(0x04U, Sent[A_START][6]); /* 1025 = 0x0401 */
    TEST_ASSERT_EQUAL_HEX8(0x01U, Sent[A_START][7]);
    Start();
    Press();
    TEST_ASSERT_EQUAL_HEX8(0x08U, Sent[A_START][6]); /* 2049 = 0x0801 */
    TEST_ASSERT_EQUAL_HEX8(0x01U, Sent[A_START][7]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(SWR024_saved_by_next_tick_is_delivered);
    RUN_TEST(SWR024_update_after_speed_in_same_tick_is_delivered);
    if (TICK_MS != 10U)
    {
        return UNITY_END(); /* ほかのテストは、10 ms の周期で数えた期限を使う */
    }
    RUN_TEST(SWR024_delivers_once_after_saved);
    RUN_TEST(SWR013_failed_save_is_not_delivered);
    RUN_TEST(SWR013_restart_before_and_after_saved);
    RUN_TEST(SWR024_frames_while_saving);
    RUN_TEST(SWR024_late_save_is_not_delivered);
    RUN_TEST(SWR024_late_speed_becomes_unknown_before_next_command);
    RUN_TEST(SWR024_keeps_arrival_order);
    RUN_TEST(SWR024_failed_save_lets_next_one_pass);
    RUN_TEST(SWR024_newer_frame_dropped_before_failed_save);
    RUN_TEST(SWR021_challenge_is_used_when_command_arrives);
    RUN_TEST(SWR021_next_challenge_waits_for_command);
    RUN_TEST(SWR022_judges_time_at_arrival);
    RUN_TEST(SWR022_challenge_before_press_is_not_answered);
    RUN_TEST(SWR023_lost_challenge_times_out);
    RUN_TEST(SWR033_replaced_key_drops_held_frames);
    RUN_TEST(SWR036_must_be_stopped_at_arrival_and_after_save);
    RUN_TEST(SWR036_update_waits_for_speed_delivered_before_it);
    RUN_TEST(SWR036_update_arriving_in_same_tick_as_delivery_waits);
    RUN_TEST(SWR012_update_dropped_while_saving_cannot_be_replayed);
    RUN_TEST(SWR012_dropped_update_is_refused_even_if_not_saved);
    RUN_TEST(SWR014_reserves_at_start);
    RUN_TEST(SWR014_does_not_start_without_reservation);
    RUN_TEST(SWR014_next_reservation_is_made_in_advance);
    RUN_TEST(SWR014_stops_at_end_of_reservation);
    return UNITY_END();
}

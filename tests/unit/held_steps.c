/* 保存を待つフレームのテストの、手順。差し替えた部品は held_bench.c */
#include <string.h>

#include "Bsw_Cfg.h"
#include "Csm_Types.h"
#include "KeyM.h"
#include "SecPdu.h"
#include "frame.h"
#include "held_bench.h"
#include "unity.h"

#define ONE_TICK (1U)

static const TestFrame NoFrame = {.index = 0U};

void NextTick(void)
{
    Bench_MoveClock(ONE_TICK);
    SecPdu_MainFunction();
}

void Receive(TestFrame frame)
{
    static TestFrame given;
    uint8_t length;

    given = frame;
    length = (uint8_t)given.length;
    SecPdu_RxIndication(Bsw_Messages[given.index].canId, given.data, length);
    given = NoFrame;
}

void ReceiveNew(uint8_t index, const uint8_t *payload)
{
    TestFrame frame;

    TEST_ASSERT_NOT_NULL(payload);
    frame = Craft(index, payload);
    Receive(frame);
}

void ReceiveCommand(void)
{
    static uint8_t challenge[LENGTH];

    IssueChallenge(challenge);
    ReceiveAnswer(challenge);
    explicit_bzero(challenge, LENGTH);
}

TestFrame CraftUpdate(void)
{
    TestFrame result;
    static uint8_t payload[KEYM_UPDATE_LENGTH];

    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
    payload[0] = UNLOCK_KEY;
    (void)memset(&payload[KEYM_KEY_AT], NEW_FILL, CSM_KEY_LENGTH);
    result = Craft(UPDATE, payload);
    explicit_bzero(payload, KEYM_UPDATE_LENGTH);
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
    TEST_ASSERT_EQUAL_HEX8(NEW_FILL, Bench_UnlockKey());
}

void AssertStillUnlocks(void)
{
    Bench_ClearDelivered();
    Bench_ClearEvents();
    ReceiveCommand();
    Complete(B_CMD, TRUE);
    NextTick();
    TEST_ASSERT_EQUAL_STRING("C", Bench_Delivered());
    TEST_ASSERT_EQUAL_STRING("", Bench_Events());
}

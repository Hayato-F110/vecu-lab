/* 保存を待つフレームのテスト（test_held〜）の設定 */
#include "held_config.h"

#include "Bsw_Cfg.h"
#include "KeyM.h"
#include "exchange.h"
#include "held_bench.h"
#include "unity.h"

/* 周期の長さ。CMakeLists.txt が、設定で許すいちばん長い周期（66 ms）でも作る */
#ifndef TICK_MS
#define TICK_MS (10U)
#define HOLD_TICKS (20U)   /* 200 ms */
#define ANSWER_TICKS (17U) /* 170 ms */
#endif

const Bsw_EcuConfig Bsw_Ecu = {.name = "test",
                               .tickMs = TICK_MS,
                               .holdLimitTicks = HOLD_TICKS,
                               .answerLimitTicks = ANSWER_TICKS,
                               .messageCount = MESSAGES};
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {
    {.name = "CMD",
     .canId = CMD_ID,
     .dataId = CMD_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = FALSE,
     .role = BSW_ROLE_COMMAND,
     .commandIndex = B_CMD,
     .startIndex = B_START,
     .challengeIndex = B_CHALLENGE,
     .timeoutTicks = LIMIT},
    {.name = "START",
     .canId = START_ID,
     .dataId = START_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = FALSE,
     .role = BSW_ROLE_START,
     .commandIndex = B_CMD,
     .startIndex = B_START,
     .challengeIndex = B_CHALLENGE,
     .timeoutTicks = LIMIT},
    {.name = "CHALLENGE",
     .canId = CHALLENGE_ID,
     .dataId = CHALLENGE_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = TRUE,
     .role = BSW_ROLE_CHALLENGE,
     .commandIndex = B_CMD,
     .startIndex = B_START,
     .challengeIndex = B_CHALLENGE,
     .timeoutTicks = LIMIT},
    {.name = "UPDATE",
     .canId = UPDATE_ID,
     .dataId = UPDATE_ID,
     .keyId = UPDATE_KEY,
     .payloadLength = KEYM_UPDATE_LENGTH,
     .role = BSW_ROLE_KEY_UPDATE,
     .targetKeyId = UNLOCK_KEY,
     .statusIndex = B_CHALLENGE}, /* 返事の中身は見ないので、送れるメッセージなら何でもよい */
    {.name = "SPEED", .canId = 0x140U, .dataId = 0x140U, .keyId = SPEED_KEY, .payloadLength = LENGTH},
    {.name = "A_CMD",
     .canId = 0x150U,
     .dataId = 0x150U,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = TRUE,
     .role = BSW_ROLE_COMMAND,
     .commandIndex = A_CMD,
     .startIndex = A_START,
     .challengeIndex = A_CHALLENGE,
     .timeoutTicks = LIMIT},
    {.name = "A_START",
     .canId = 0x151U,
     .dataId = 0x151U,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = TRUE,
     .role = BSW_ROLE_START,
     .commandIndex = A_CMD,
     .startIndex = A_START,
     .challengeIndex = A_CHALLENGE,
     .timeoutTicks = LIMIT},
    {.name = "A_CHALLENGE",
     .canId = 0x152U,
     .dataId = 0x152U,
     .keyId = EXCHANGE_KEY,
     .payloadLength = EXCHANGE_LENGTH,
     .isTx = FALSE,
     .role = BSW_ROLE_CHALLENGE,
     .commandIndex = A_CMD,
     .startIndex = A_START,
     .challengeIndex = A_CHALLENGE,
     .timeoutTicks = LIMIT},
};

const uint8_t One[LENGTH] = {1U};
const uint8_t Zero[LENGTH] = {0U};

uint8_t Bench_IndexOf(uint32_t id)
{
    uint8_t i;
    uint8_t found;

    found = MESSAGES;
    for (i = 0U; i < MESSAGES; i++)
    {
        if (Bsw_Messages[i].canId == id)
        {
            found = i;
        }
        else
        {
            /* ほかのメッセージ */
        }
    }
    TEST_ASSERT_LESS_THAN_UINT8(MESSAGES, found);
    return found;
}

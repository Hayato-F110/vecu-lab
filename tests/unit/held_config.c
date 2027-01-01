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
#define HOLD_TICKS (20U) /* 200 ms */
#endif

const Bsw_EcuConfig Bsw_Ecu = {
    .name = "test", .tickMs = TICK_MS, .holdLimitTicks = HOLD_TICKS, .messageCount = MESSAGES};
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {
    EXCHANGE_MESSAGE("CMD", CMD_ID, FALSE, BSW_ROLE_COMMAND, B_CMD, LIMIT),
    EXCHANGE_MESSAGE("START", START_ID, FALSE, BSW_ROLE_START, B_CMD, LIMIT),
    EXCHANGE_MESSAGE("CHALLENGE", CHALLENGE_ID, TRUE, BSW_ROLE_CHALLENGE, B_CMD, LIMIT),
    {.name = "UPDATE",
     .canId = UPDATE_ID,
     .dataId = UPDATE_ID,
     .keyId = UPDATE_KEY,
     .payloadLength = KEYM_UPDATE_LENGTH,
     .role = BSW_ROLE_KEY_UPDATE,
     .targetKeyId = UNLOCK_KEY,
     .statusIndex = B_CHALLENGE}, /* 返事の中身は見ないので、送れるメッセージなら何でもよい */
    {.name = "SPEED", .canId = 0x140U, .dataId = 0x140U, .keyId = SPEED_KEY, .payloadLength = LENGTH},
    EXCHANGE_MESSAGE("A_CMD", 0x150U, TRUE, BSW_ROLE_COMMAND, A_CMD, LIMIT),
    EXCHANGE_MESSAGE("A_START", 0x151U, TRUE, BSW_ROLE_START, A_CMD, LIMIT),
    EXCHANGE_MESSAGE("A_CHALLENGE", 0x152U, FALSE, BSW_ROLE_CHALLENGE, A_CMD, LIMIT),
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

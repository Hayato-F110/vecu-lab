/* keym_config.h の設定の中身 */
#include "keym_config.h"

#include "Bsw_Cfg.h"
#include "exchange.h"
#include "KeyM.h"

const Bsw_EcuConfig Bsw_Ecu = {
    .name = "test", .tickMs = 10U, .holdLimitTicks = 20U, .messageCount = MESSAGES};
const Bsw_MessageConfig Bsw_Messages[MESSAGES] = {
    EXCHANGE_MESSAGE("A_CMD", CMD_ID, TRUE, BSW_ROLE_COMMAND, 0U, TIMEOUT),
    EXCHANGE_MESSAGE("A_START", START_ID, TRUE, BSW_ROLE_START, 0U, TIMEOUT),
    EXCHANGE_MESSAGE("A_CHALLENGE", CHALLENGE_ID, FALSE, BSW_ROLE_CHALLENGE, 0U, TIMEOUT),
    EXCHANGE_MESSAGE("B_CMD", CMD_ID, FALSE, BSW_ROLE_COMMAND, 3U, TIMEOUT),
    EXCHANGE_MESSAGE("B_START", START_ID, FALSE, BSW_ROLE_START, 3U, TIMEOUT),
    EXCHANGE_MESSAGE("B_CHALLENGE", CHALLENGE_ID, TRUE, BSW_ROLE_CHALLENGE, 3U, TIMEOUT),
    {.name = "UPDATE",
     .canId = UPDATE_ID,
     .dataId = UPDATE_ID,
     .keyId = UPDATE_KEY,
     .payloadLength = KEYM_UPDATE_LENGTH,
     .isTx = FALSE,
     .role = BSW_ROLE_KEY_UPDATE,
     .targetKeyId = EXCHANGE_KEY,
     .statusIndex = STATUS},
    {.name = "STATUS",
     .canId = STATUS_ID,
     .dataId = STATUS_ID,
     .keyId = EXCHANGE_KEY,
     .payloadLength = KEYM_STATUS_LENGTH,
     .isTx = TRUE,
     .role = BSW_ROLE_PLAIN},
};

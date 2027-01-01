/* 起動のときに、設定と環境変数から決まる値。ここで決めたあとは、だれも書き換えない */
#include <stdlib.h>

#include "fuzz.h"

#define SPEED_DATA_ID (0x0140U) /* VehicleSpeed。docs/standard/02-requirements.md から書く */
#define TEXT_FUZZ_ONLY ("FUZZ_ONLY")
#define TEXT_FUZZ_TRACE ("FUZZ_TRACE")
#define ONLY_ONE (0U) /* この種類の鍵は、1つだけ */

static void NoteMessage(uint8_t index);
static void MakeKeys(void);

static FuzzSetup Setup;

const FuzzSetup *Fuzz_GetSetup(void)
{
    const FuzzSetup *place;

    place = &Setup;
    return place;
}

static void NoteMessage(uint8_t index)
{
    const Bsw_MessageConfig *message;
    uint8_t isSpeed;

    message = &Bsw_Messages[index];
    if (message->role == BSW_ROLE_COMMAND)
    {
        Setup.commands[Setup.commandCount] = index;
        Setup.commandCount = (uint8_t)(Setup.commandCount + 1U);
        Setup.isSender = message->isTx;
    }
    else if (message->role == BSW_ROLE_KEY_UPDATE)
    {
        Setup.updateIndex = index;
        Setup.unlockKeyId = message->targetKeyId;
        Setup.updateKeyId = message->keyId;
    }
    else
    {
        /* 覚えることはない */
    }
    isSpeed = Fuzz_IsSpeed(index);
    if (isSpeed == TRUE)
    {
        Setup.speedKeyId = message->keyId;
        Setup.speedIndex = index;
    }
    else
    {
        /* 車速ではない */
    }
}

static void MakeKeys(void)
{
    uint64_t seed;

    seed = Fuzz_Seed(KIND_UPDATE_KEY, ONLY_ONE);
    Fuzz_Derive(Setup.updateKey, CSM_KEY_LENGTH, seed);
    seed = Fuzz_Seed(KIND_SPEED_KEY, ONLY_ONE);
    Fuzz_Derive(Setup.speedKey, CSM_KEY_LENGTH, seed);
    seed = Fuzz_Seed(KIND_PEER_KEY, ONLY_ONE);
    Fuzz_Derive(Setup.peerKey, CSM_KEY_LENGTH, seed);
}

void Fuzz_Prepare(void)
{
    uint8_t i;
    const char *trace;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        NoteMessage(i);
    }
    MakeKeys();
    Setup.onlyRule = getenv(TEXT_FUZZ_ONLY);
    trace = getenv(TEXT_FUZZ_TRACE);
    if (trace != NULL)
    {
        Setup.isTracing = TRUE;
    }
    else
    {
        Setup.isTracing = FALSE;
    }
}

uint8_t Fuzz_IndexOfDataId(uint32_t dataId)
{
    uint8_t i;
    uint8_t found;

    found = BSW_MAX_MESSAGES;
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (Bsw_Messages[i].dataId == dataId)
        {
            found = i;
        }
        else
        {
            /* 別のメッセージ */
        }
    }
    return found;
}

uint8_t Fuzz_IndexOfCanId(uint32_t canId, uint8_t isTx)
{
    uint8_t i;
    uint8_t found;

    found = BSW_MAX_MESSAGES;
    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if ((Bsw_Messages[i].canId == canId) && (Bsw_Messages[i].isTx == isTx))
        {
            found = i;
        }
        else
        {
            /* 別のメッセージか、向きが逆 */
        }
    }
    return found;
}

uint8_t Fuzz_CommandOf(uint8_t index)
{
    uint8_t i;
    uint8_t found;
    uint8_t command;

    found = BSW_MAX_MESSAGES;
    for (i = 0U; i < Setup.commandCount; i++)
    {
        command = Setup.commands[i];
        if ((index == command) || (index == Bsw_Messages[command].startIndex) ||
            (index == Bsw_Messages[command].challengeIndex))
        {
            found = command;
        }
        else
        {
            /* 別の組 */
        }
    }
    return found;
}

uint8_t Fuzz_IsSpeed(uint8_t index)
{
    uint8_t result;

    if (Bsw_Messages[index].dataId == SPEED_DATA_ID)
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    return result;
}

uint8_t Fuzz_FrameLength(uint8_t index)
{
    uint8_t length;

    length = (uint8_t)(COUNTER_BYTES + Bsw_Messages[index].payloadLength + TAG_BYTES);
    return length;
}

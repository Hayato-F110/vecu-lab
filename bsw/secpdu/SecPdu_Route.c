/* 認証に通ったメッセージの、役割ごとの行き先（問いの手順・鍵の更新・SWC）を選ぶ */
#include "SecPdu_Route.h"

#include <stddef.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "KeyM.h"
#include "Rte_Cbk.h"

/* 認証に通った中身を、役割ごとの行き先に渡す。SWC に届くのは、問いのやり取りと鍵の更新でないものだけ */
Std_ReturnType SecPduRoute_Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload)
{
    const Bsw_MessageConfig *message;
    Std_ReturnType result;

    message = &Bsw_Messages[messageIndex];
    result = E_OK;
    if (payload == NULL)
    {
        result = E_NOT_OK;
    }
    else if (message->role == BSW_ROLE_START)
    {
        result = Challenge_OnStart(message->commandIndex, payload);
    }
    else if (message->role == BSW_ROLE_CHALLENGE)
    {
        Challenge_OnChallenge(message->commandIndex, payload);
    }
    else if (message->role == BSW_ROLE_KEY_UPDATE)
    {
        result = KeyM_OnUpdate(messageIndex, counter, payload);
    }
    else
    {
        result = Rte_OnMessage(messageIndex, payload);
    }
    return result;
}

/* SWC へ渡すメッセージか（問いの手順と鍵の更新は、BSW の中で終わる） */
uint8_t SecPduRoute_IsForSwc(uint8_t messageIndex)
{
    Bsw_MessageRole role;
    uint8_t forSwc;

    role = Bsw_Messages[messageIndex].role;
    if ((role == BSW_ROLE_PLAIN) || (role == BSW_ROLE_COMMAND))
    {
        forSwc = TRUE;
    }
    else
    {
        forSwc = FALSE;
    }
    return forSwc;
}

/* 届いた時点の車の状態や時刻で決めるものに、届いたことを伝える */
void SecPduRoute_NotifyArrival(uint8_t messageIndex)
{
    const Bsw_MessageConfig *message;

    message = &Bsw_Messages[messageIndex];
    if (message->role == BSW_ROLE_CHALLENGE)
    {
        Challenge_OnArrival(message->commandIndex);
    }
    else if (message->role == BSW_ROLE_KEY_UPDATE)
    {
        KeyM_OnArrival(messageIndex);
    }
    else
    {
        /* 届いた時点で決めることはない */
    }
}

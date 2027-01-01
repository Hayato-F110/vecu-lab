/* 認証に通ったメッセージの、役割ごとの行き先（問いの手順・鍵の更新・SWC）を選ぶ */
#include "SecPdu_Route.h"

#include <stddef.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "KeyM.h"
#include "Rte_Cbk.h"

/* 認証に通った、いちばん大きい番号。保存できずに断っても進める。「相手は動いている」の知らせだけに使い、
 * 再送の検知には使わない */
static uint64_t SeenCounters[BSW_MAX_MESSAGES];

/* 認証に通った中身を、役割ごとの行き先に渡す。SWC に届くのは、問いのやり取りと鍵の更新でないものだけ */
Std_ReturnType SecPduRoute_Deliver(uint8_t messageIndex, uint64_t counter, const uint8_t *payload,
                                   uint8_t firstSeen)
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
        if (result == E_NO_DATA)
        {
            SecPduRoute_NotifyUnanswered(messageIndex, firstSeen);
            result = E_OK; /* 中身は正しい。理由は記録ずみ */
        }
        else
        {
            /* 問いを返したか、中身が決まりにない */
        }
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

void SecPduRoute_SetSeen(uint8_t messageIndex, uint64_t counter)
{
    SeenCounters[messageIndex] = counter;
}

/* 保存できずに断ったフレームは、送り直すとまた認証に通る。録ったフレームの再送で、届かない故障を
 * 消させない（SWR-051） */
uint8_t SecPduRoute_IsFirstSeen(uint8_t messageIndex, uint64_t counter)
{
    uint8_t firstSeen;

    if (counter > SeenCounters[messageIndex])
    {
        SeenCounters[messageIndex] = counter;
        firstSeen = TRUE;
    }
    else
    {
        firstSeen = FALSE;
    }
    return firstSeen;
}

/* 送り手が動いていることを、SWC が届かない故障の見分けに使う（SWR-051）。認証に通ったフレームだけで呼ぶ */
void SecPduRoute_NotifyAlive(uint8_t messageIndex, uint8_t firstSeen)
{
    uint8_t forSwc;

    forSwc = SecPduRoute_IsForSwc(messageIndex);
    if ((forSwc == TRUE) && (firstSeen == TRUE))
    {
        Rte_OnMessageArrived(messageIndex);
    }
    else
    {
        /* 再送か、開始の合図など。問いを返せるのに答えが来ないことも、届かないということ */
    }
}

/* 開始の合図に、この ECU の都合（番号の保存の失敗・遅れ、乱数・送信の失敗）で
 * 問いを返せない。送り手を疑わせない（SWR-051） */
void SecPduRoute_NotifyUnanswered(uint8_t messageIndex, uint8_t firstSeen)
{
    const Bsw_MessageConfig *message;

    message = &Bsw_Messages[messageIndex];
    if ((message->role == BSW_ROLE_START) && (firstSeen == TRUE))
    {
        Rte_OnMessageArrived(message->commandIndex);
    }
    else
    {
        /* 再送か、届いた時に知らせたメッセージ */
    }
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

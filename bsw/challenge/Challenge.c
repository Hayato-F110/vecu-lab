/* 問い（チャレンジ・レスポンス）の管理（SWR-020〜SWR-023）。
 * 止めておいた正規のフレームをあとで流す攻撃を、受け手が毎回ちがう値（問い）を出して防ぐ。
 *   送り手：START を送って待つ → CHALLENGE が時間内に届いたら、問いを含めて COMMAND を1回送る
 *   受け手：START を受けるたびに問いを作って送る → その問いを含む COMMAND を、時間内に1回だけ通す
 * 暗号化・認証・再送の検知は SecPdu がする。ここに来る値は、どれも認証に通っている。
 */
#include <string.h>

#include "Bsw.h"

/* 受け手：出した問い */
typedef struct
{
    uint8_t value[CHALLENGE_LENGTH];
    uint32_t startTick;
    bool valid;
} IssuedChallenge;

/* 送り手：問いを待っている要求 */
typedef struct
{
    uint8_t payload[BSW_MAX_PAYLOAD];
    uint32_t startTick;
    bool pending;
    bool arrived; /* 問いは時間内に届いた。カウンターの保存を待っている */
} WaitingRequest;

static IssuedChallenge Issued[BSW_MAX_MESSAGES];
static WaitingRequest Waiting[BSW_MAX_MESSAGES];

static bool IsWithinTime(uint8_t commandIndex, uint32_t startTick);

/* 時計の値が 0 に戻っても、符号なしの引き算なので正しい経過になる。ただし、経過が時計の一周より
 * 短い間だけ。それより長く残る値は、Challenge_MainFunction が片付ける。
 * 例外は、問いが届いて保存を待つ間（docs/standard/06-safety-and-security.md の「残るリスク」） */
static bool IsWithinTime(uint8_t commandIndex, uint32_t startTick)
{
    return (Os_GetTick() - startTick) < Bsw_Messages[commandIndex].timeoutTicks;
}

void Challenge_Init(void)
{
    (void)memset(Issued, 0, sizeof(Issued));
    (void)memset(Waiting, 0, sizeof(Waiting));
}

void Challenge_MainFunction(void)
{
    uint8_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        if (!IsWithinTime(i, Issued[i].startTick))
        {
            /* 片付けないと、時計が一周したときに、また時間内に見える。止めておいた要求が通ってしまう */
            Issued[i].valid = false;
        }
        else
        {
            /* 時間内。または、まだ出していない */
        }
        if (Waiting[i].pending && (!Waiting[i].arrived))
        {
            if (!IsWithinTime(i, Waiting[i].startTick))
            {
                Waiting[i].pending = false;
                Dem_Report("CHALLENGE_TIMEOUT", Bsw_Messages[i].name);
            }
            else
            {
                /* 時間内。まだ待つ */
            }
        }
        else
        {
            /* 待っていない。または、問いは時間内に届いている */
        }
    }
}

Std_ReturnType Challenge_Request(uint8_t commandIndex, const uint8_t *payload)
{
    const Bsw_MessageConfig *command;
    WaitingRequest *request;
    static const uint8_t start[CHALLENGE_LENGTH] = {0};
    Std_ReturnType result;

    command = &Bsw_Messages[commandIndex];
    request = &Waiting[commandIndex];
    result = E_NOT_OK;
    if (payload != NULL)
    {
        result = SecPdu_Send(command->startIndex, start, NULL);
        /* 送れなかったときは待たない。前の操作の待ちも、この操作で置き換える */
        request->pending = (result == E_OK);
        request->arrived = false; /* 前の操作への問いには答えない */
        request->startTick = Os_GetTick();
        (void)memcpy(request->payload, payload, command->payloadLength);
    }
    else
    {
        /* 送る中身がない。前の操作の待ちも変えない */
    }
    return result;
}

void Challenge_OnArrival(uint8_t commandIndex)
{
    WaitingRequest *request;

    request = &Waiting[commandIndex];
    /* 時間切れは MainFunction でも見るが、同じ周期ではフレームの処理が先なので、ここでも見る */
    request->arrived = request->pending && IsWithinTime(commandIndex, request->startTick);
}

void Challenge_OnLost(uint8_t commandIndex)
{
    Waiting[commandIndex].arrived = false;
}

void Challenge_OnChallenge(uint8_t commandIndex, const uint8_t *challenge)
{
    WaitingRequest *request;

    request = &Waiting[commandIndex];
    if ((challenge != NULL) && request->pending && request->arrived)
    {
        /* 1回の操作に、答えは1回だけ */
        request->pending = false;
        request->arrived = false;
        (void)SecPdu_Send(commandIndex, request->payload, challenge); /* 失敗は SecPdu が記録する */
    }
    else
    {
        /* 自分が頼んでいない問い。答えると、止めておいた開始の合図で解錠されてしまう */
        Dem_Report("CHALLENGE_UNEXPECTED", Bsw_Messages[Bsw_Messages[commandIndex].challengeIndex].name);
    }
}

Std_ReturnType Challenge_OnStart(uint8_t commandIndex, const uint8_t *payload)
{
    uint32_t i;
    const Bsw_MessageConfig *command;
    IssuedChallenge *issued;
    uint8_t bits;
    Std_ReturnType result;

    command = &Bsw_Messages[commandIndex];
    issued = &Issued[commandIndex];
    bits = 0U;
    result = E_OK;
    for (i = 0U; (i < CHALLENGE_LENGTH) && (payload != NULL); i++)
    {
        bits |= payload[i];
    }
    if ((payload == NULL) || (bits != 0U))
    {
        result = E_NOT_OK; /* 中身は全部 0 と決めてある（SWR-015） */
    }
    else
    {
        issued->valid = false; /* 前の問いは、新しい問いを出せなくても使わせない */
        if (Csm_RandomGenerate(issued->value, CHALLENGE_LENGTH) != E_OK)
        {
            /* 予測できる値で代わりにしない。問いを出さないので、解錠しない側に倒れる */
            Dem_Report("RANDOM_FAILED", Bsw_Messages[command->challengeIndex].name);
        }
        else if (SecPdu_Send(command->challengeIndex, issued->value, NULL) == E_OK)
        {
            issued->startTick = Os_GetTick();
            issued->valid = true;
        }
        else
        {
            /* 送れなかった。SecPdu が記録ずみ */
        }
    }
    return result;
}

bool Challenge_GetValid(uint8_t commandIndex, uint8_t *challenge)
{
    const IssuedChallenge *issued;
    bool valid;

    issued = &Issued[commandIndex];
    valid = (challenge != NULL) && issued->valid && IsWithinTime(commandIndex, issued->startTick);
    if (valid)
    {
        (void)memcpy(challenge, issued->value, CHALLENGE_LENGTH);
    }
    else
    {
        /* 有効な問いがない。challenge には書かない */
    }
    return valid;
}

void Challenge_Use(uint8_t commandIndex)
{
    Issued[commandIndex].valid = false;
}

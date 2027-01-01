/* 問い（チャレンジ・レスポンス）の管理（SWR-020〜SWR-023）。
 * 止めておいた正規のフレームをあとで流す攻撃を、受け手が毎回ちがう値（問い）を出して防ぐ。
 *   送り手：START を送って待つ → CHALLENGE が時間内に届いたら、問いを含めて COMMAND を1回送る
 *   受け手：START を受けるたびに問いを作って送る → その問いを含む COMMAND を、時間内に1回だけ通す
 * 暗号化・認証・再送の検知は SecPdu がする。ここに来る値は、どれも認証に通っている。
 */
#include "Challenge.h"

#include <stddef.h>
#include <string.h>

#include "Bsw_Cfg.h"
#include "Csm.h"
#include "Dem.h"
#include "Os.h"
#include "SecPdu.h"

/* 受け手：出した問い */
typedef struct
{
    uint8_t value[CHALLENGE_LENGTH];
    uint32_t startTick;
    uint8_t valid;
} IssuedChallenge;

/* 送り手：問いを待っている要求 */
typedef struct
{
    uint8_t payload[BSW_MAX_PAYLOAD];
    uint32_t startTick;
    uint8_t pending;
    uint8_t arrived; /* 問いは時間内に届いた。カウンターの保存を待っている */
} WaitingRequest;

static uint8_t IsWithinTime(uint8_t commandIndex, uint32_t startTick);
static void ExpireIssued(uint8_t commandIndex);
static void ExpireWaiting(uint8_t commandIndex);
static uint8_t Issue(uint8_t commandIndex);

/* 何も待っていない、初めの値 */

static IssuedChallenge IssuedChallenges[BSW_MAX_MESSAGES];
static WaitingRequest Waiting[BSW_MAX_MESSAGES];

/* 時計の値が 0 に戻っても、符号なしの引き算なので正しい経過になる。ただし、経過が時計の一周より
 * 短い間だけ。それより長く残る値は、Challenge_MainFunction が片付ける。
 * 問いが届いて保存を待つ時間は、SecPdu_Held.c が打ち切る */
static uint8_t IsWithinTime(uint8_t commandIndex, uint32_t startTick)
{
    uint32_t now;
    uint32_t elapsed;
    uint8_t within;

    now = Os_GetTick();
    elapsed = now - startTick;
    if (elapsed < Bsw_Messages[commandIndex].timeoutTicks)
    {
        within = TRUE;
    }
    else
    {
        within = FALSE;
    }
    return within;
}

void Challenge_Init(void)
{
    static const WaitingRequest noWaiting = {.pending = FALSE};
    static const IssuedChallenge noIssued = {.valid = FALSE};
    uint8_t i;

    for (i = 0U; i < BSW_MAX_MESSAGES; i++)
    {
        IssuedChallenges[i] = noIssued;
        Waiting[i] = noWaiting;
    }
}

static void ExpireIssued(uint8_t commandIndex)
{
    uint8_t within;

    within = IsWithinTime(commandIndex, IssuedChallenges[commandIndex].startTick);
    if (within == FALSE)
    {
        /* 片付けないと、時計が一周したときに、また時間内に見える。止めておいた要求が通ってしまう */
        IssuedChallenges[commandIndex].valid = FALSE;
    }
    else
    {
        /* 時間内。または、まだ出していない */
    }
}

static void ExpireWaiting(uint8_t commandIndex)
{
    uint8_t within;

    within = IsWithinTime(commandIndex, Waiting[commandIndex].startTick);
    if ((Waiting[commandIndex].pending == TRUE) && (Waiting[commandIndex].arrived == FALSE) &&
        (within == FALSE))
    {
        Waiting[commandIndex].pending = FALSE;
        Dem_Report(DEM_CHALLENGE_TIMEOUT, Bsw_Messages[commandIndex].name);
    }
    else
    {
        /* 待っていないか、まだ時間内か、問いは時間内に届いている */
    }
}

void Challenge_MainFunction(void)
{
    uint8_t i;

    for (i = 0U; i < Bsw_Ecu.messageCount; i++)
    {
        ExpireIssued(i);
        ExpireWaiting(i);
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
        if (result == E_OK)
        {
            request->pending = TRUE;
        }
        else
        {
            request->pending = FALSE;
        }
        request->arrived = FALSE; /* 前の操作への問いには答えない */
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
    uint8_t within;

    request = &Waiting[commandIndex];
    /* 時間切れは MainFunction でも見るが、同じ周期ではフレームの処理が先なので、ここでも見る */
    within = IsWithinTime(commandIndex, request->startTick);
    if ((request->pending == TRUE) && (within == TRUE))
    {
        request->arrived = TRUE;
    }
    else
    {
        request->arrived = FALSE;
    }
}

void Challenge_OnLost(uint8_t commandIndex)
{
    Waiting[commandIndex].arrived = FALSE;
}

void Challenge_OnChallenge(uint8_t commandIndex, const uint8_t *challenge)
{
    WaitingRequest *request;
    uint8_t challengeIndex;

    request = &Waiting[commandIndex];
    challengeIndex = Bsw_Messages[commandIndex].challengeIndex;
    if ((challenge != NULL) && (request->pending == TRUE) && (request->arrived == TRUE))
    {
        /* 1回の操作に、答えは1回だけ */
        request->pending = FALSE;
        request->arrived = FALSE;
        (void)SecPdu_Send(commandIndex, request->payload, challenge); /* 失敗は SecPdu が記録する */
    }
    else
    {
        /* 自分が頼んでいない問い。答えると、止めておいた開始の合図で解錠されてしまう */
        Dem_Report(DEM_CHALLENGE_UNEXPECTED, Bsw_Messages[challengeIndex].name);
    }
}

/* 問いを1つ作って送れたら TRUE。前の問いは、新しい問いを出せなくても使わせない */
static uint8_t Issue(uint8_t commandIndex)
{
    IssuedChallenge *issued;
    uint8_t challengeIndex;
    Std_ReturnType made;
    Std_ReturnType sent;

    issued = &IssuedChallenges[commandIndex];
    challengeIndex = Bsw_Messages[commandIndex].challengeIndex;
    sent = E_NOT_OK;
    issued->valid = FALSE;
    made = Csm_RandomGenerate(issued->value, CHALLENGE_LENGTH);
    if (made != E_OK)
    {
        /* 予測できる値で代わりにしない。問いを出さないので、解錠しない側に倒れる */
        Dem_Report(DEM_RANDOM_FAILED, Bsw_Messages[challengeIndex].name);
    }
    else
    {
        sent = SecPdu_Send(challengeIndex, issued->value, NULL);
    }
    if (sent == E_OK)
    {
        issued->startTick = Os_GetTick();
        issued->valid = TRUE;
    }
    else
    {
        /* 作れないか、送れなかった。どちらも記録ずみ */
    }
    return issued->valid;
}

Std_ReturnType Challenge_OnStart(uint8_t commandIndex, const uint8_t *payload)
{
    uint8_t bits;
    uint8_t issued;
    Std_ReturnType result;
    uint32_t i;

    bits = 0U;
    result = E_NOT_OK;
    if (payload != NULL)
    {
        for (i = 0U; i < CHALLENGE_LENGTH; i++)
        {
            bits |= payload[i];
        }
    }
    else
    {
        bits = BYTE_MASK; /* 中身がない。断る */
    }
    if (bits == NO_BITS)
    {
        issued = Issue(commandIndex);
        if (issued == TRUE)
        {
            result = E_OK;
        }
        else
        {
            result = E_NO_DATA;
        }
    }
    else
    {
        /* 中身は全部 0 と決めてある（SWR-015） */
    }
    return result;
}

uint8_t Challenge_GetValid(uint8_t commandIndex, uint8_t *challenge)
{
    const IssuedChallenge *issued;
    uint8_t within;
    uint8_t valid;

    issued = &IssuedChallenges[commandIndex];
    within = IsWithinTime(commandIndex, issued->startTick);
    if ((challenge != NULL) && (issued->valid == TRUE) && (within == TRUE))
    {
        valid = TRUE;
        (void)memcpy(challenge, issued->value, CHALLENGE_LENGTH);
    }
    else
    {
        valid = FALSE;
        /* 有効な問いがない。challenge には書かない */
    }
    return valid;
}

void Challenge_Use(uint8_t commandIndex)
{
    IssuedChallenges[commandIndex].valid = FALSE;
}

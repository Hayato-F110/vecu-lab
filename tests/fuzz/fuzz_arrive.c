/* 模型：フレームが届いたときに起きるはずのこと。通れば列に並べ、断れば理由を記録する */
#include "fuzz_model.h"

#define TEXT_NEW_KEY_ACCEPTED ("NEW_KEY_ACCEPTED")
#define TEXT_OLD_KEY_REJECTED ("OLD_KEY_REJECTED")
#define TEXT_REPLAY_REJECTED ("REPLAY_REJECTED")
#define TEXT_STASHED_SPEED_REJECTED ("STASHED_SPEED_REJECTED")
#define TEXT_STASHED_UNLOCK_REJECTED ("STASHED_UNLOCK_REJECTED")

static void NoteArrived(uint8_t index);
static void ExpectArrival(Judgement judged);
static void ExpectAccepted(struct canfd_frame frame, Judgement judged);
static void SawAttackRejected(Judgement judged, FrameOrigin origin, uint8_t wasValid);
static void ExpectRejected(const IncomingFrame *incoming, Judgement judged);
static void SawStashedRejected(uint8_t index);

/* 問いが届いた。時間は、届いた時点で見る（SWR-022） */
static void NoteArrived(uint8_t index)
{
    Model *model;
    uint8_t command;
    uint8_t waiting;

    if (Bsw_Messages[index].role == BSW_ROLE_CHALLENGE)
    {
        model = Fuzz_EditModel();
        command = Fuzz_CommandOf(index);
        waiting = Fuzz_IsWaiting(command);
        model->exchange[command].arrived = waiting;
    }
    else
    {
        /* 問いではない */
    }
}

/* 認証に通ったフレームが届いた。前の分の保存を待っていれば、番号だけを覚えて捨てる */
static void ExpectArrival(Judgement judged)
{
    const PendingFrame *pending;

    pending = Fuzz_FindPending(judged.index);
    if (pending == NULL)
    {
        NoteArrived(judged.index);
        Fuzz_ExpectHold(judged, FALSE);
        Fuzz_ExpectDrain();
    }
    else
    {
        Fuzz_DropNewer(judged);
    }
}

static void ExpectAccepted(struct canfd_frame frame, Judgement judged)
{
    const FuzzSetup *setup;
    Model *model;
    uint32_t mask;
    uint32_t slot;

    setup = Fuzz_GetSetup();
    model = Fuzz_EditModel();
    if (Bsw_Messages[judged.index].role == BSW_ROLE_COMMAND)
    {
        model->exchange[judged.index].issued = FALSE; /* 認証に通った要求1回で使い終わる */
    }
    else
    {
        /* 問いを使わない */
    }
    mask = SLOTS - 1U; /* SLOTS は2の累乗 */
    slot = model->acceptedCount & mask;
    model->accepted[slot] = frame;
    model->acceptedCount = Fuzz_Next(model->acceptedCount);
    if ((Bsw_Messages[judged.index].keyId == setup->unlockKeyId) && (model->keyChanges > NONE))
    {
        Fuzz_Saw(TEXT_NEW_KEY_ACCEPTED);
    }
    else
    {
        /* 始めの鍵か、替わらない鍵 */
    }
    ExpectArrival(judged);
}

/* 止めておいたフレームを、問いで断った場面 */
static void SawStashedRejected(uint8_t index)
{
    uint8_t isSpeed;

    isSpeed = Fuzz_IsSpeed(index);
    if (isSpeed == TRUE)
    {
        Fuzz_Saw(TEXT_STASHED_SPEED_REJECTED);
    }
    else
    {
        Fuzz_Saw(TEXT_STASHED_UNLOCK_REJECTED);
    }
}

/* 攻撃の形のフレームを断った場面まで届いたか */
static void SawAttackRejected(Judgement judged, FrameOrigin origin, uint8_t wasValid)
{
    if ((judged.verdict != ACCEPT) && (origin == FROM_REPLAY))
    {
        Fuzz_Saw(TEXT_REPLAY_REJECTED);
    }
    else
    {
        /* 再送ではない */
    }
    /* カウンターは新しいのに、問いで断られたものだけを数える（止めておく攻撃。TS-006） */
    if ((wasValid == TRUE) && ((judged.verdict == REJECT_CHALLENGE) || (judged.verdict == REJECT_AUTH)) &&
        (Bsw_Messages[judged.index].role == BSW_ROLE_COMMAND))
    {
        SawStashedRejected(judged.index);
    }
    else
    {
        /* 取っておいたフレームではない */
    }
}

/* 断った理由の記録 */
static void ExpectRejected(const IncomingFrame *incoming, Judgement judged)
{
    static const char *const reasons[] = {"", "LENGTH_INVALID", "FRESHNESS_FAILED", "CHALLENGE_MISSING",
                                          "AUTH_FAILED"}; /* FuzzVerdict の順 */
    uint8_t isOld;

    if ((incoming != NULL) && (judged.verdict < ACCEPT))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    Fuzz_ExpectEvent(reasons[judged.verdict], Bsw_Messages[judged.index].name);
    if ((judged.verdict == REJECT_AUTH) && (incoming->choseOldKey == TRUE))
    {
        isOld = TRUE;
    }
    else
    {
        isOld = FALSE;
    }
    if (isOld == TRUE)
    {
        isOld = Fuzz_IsOnlyKeyOld(judged.index, incoming->frame.data);
    }
    else
    {
        /* 前の鍵で作ったフレームではない */
    }
    if (isOld == TRUE)
    {
        Fuzz_Saw(TEXT_OLD_KEY_REJECTED);
    }
    else
    {
        /* 同じく */
    }
}

void Fuzz_ExpectFrame(const IncomingFrame *incoming, Judgement judged)
{

    if (incoming != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    if (judged.index >= BSW_MAX_MESSAGES)
    {
        /* 受け取るメッセージではない。何も起きない */
    }
    else if (judged.verdict == ACCEPT)
    {
        ExpectAccepted(incoming->frame, judged);
        SawAttackRejected(judged, incoming->origin, incoming->wasValid);
    }
    else
    {
        ExpectRejected(incoming, judged);
        SawAttackRejected(judged, incoming->origin, incoming->wasValid);
    }
}

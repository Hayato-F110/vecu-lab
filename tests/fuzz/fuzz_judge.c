/* 模型：届いたフレームを、通すか断るか。状態は変えない */
#include <string.h>

#include "fuzz_model.h"

static SealInput SealingOf(uint8_t index);
static FuzzVerdict JudgeTag(const struct canfd_frame *frame, Judgement *judged);
static FuzzVerdict JudgeKnown(const struct canfd_frame *frame, Judgement *judged);

static const Judgement NoJudgement = {.index = 0U};

/* このメッセージを、いま守るはずの鍵と問い */
static SealInput SealingOf(uint8_t index)
{
    const Model *model;
    SealInput with;

    model = Fuzz_GetModel();
    with.cipher = Fuzz_ModelKey(Bsw_Messages[index].keyId);
    with.challenge = NULL;
    with.counter = 0U;
    with.index = index;
    if (Bsw_Messages[index].role == BSW_ROLE_COMMAND)
    {
        with.challenge = model->exchange[index].issuedValue;
    }
    else
    {
        /* 問いを使わない */
    }
    return with;
}

static FuzzVerdict JudgeTag(const struct canfd_frame *frame, Judgement *judged)
{
    SealInput with;
    FuzzVerdict verdict;
    uint8_t opened;

    if ((frame != NULL) && (judged != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    with = SealingOf(judged->index);
    opened = Fuzz_Unseal(with, frame->data, judged->payload);
    verdict = REJECT_AUTH;
    if (opened == TRUE)
    {
        verdict = ACCEPT;
    }
    else
    {
        /* 鍵か、問いか、中身が違う */
    }
    return verdict;
}

/* 知っている CAN ID のフレーム */
static FuzzVerdict JudgeKnown(const struct canfd_frame *frame, Judgement *judged)
{
    FuzzVerdict verdict;
    uint64_t last;
    uint8_t length;
    uint8_t issued;

    if ((frame != NULL) && (judged != NULL))
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    length = Fuzz_FrameLength(judged->index);
    last = Fuzz_LastCounter(judged->index);
    issued = Fuzz_IsIssued(judged->index);
    judged->counter = Fuzz_GetNumber(frame->data, COUNTER_BYTES);
    if (frame->len != length)
    {
        verdict = REJECT_LENGTH;
    }
    else if (judged->counter <= last)
    {
        verdict = REJECT_FRESHNESS;
    }
    else if ((issued == FALSE) && (Bsw_Messages[judged->index].role == BSW_ROLE_COMMAND))
    {
        verdict = REJECT_CHALLENGE;
    }
    else
    {
        verdict = JudgeTag(frame, judged);
    }
    return verdict;
}

Judgement Fuzz_Judge(const IncomingFrame *incoming)
{
    static Judgement judged;
    Judgement result;
    size_t length;

    if (incoming != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    length = sizeof(judged);
    explicit_bzero(&judged, length);
    judged.verdict = REJECT_SILENT;
    judged.index = BSW_MAX_MESSAGES;
    if ((incoming->size == CANFD_MTU) && (incoming->frame.len <= CANFD_MAX_DLEN))
    {
        judged.index = Fuzz_IndexOfCanId(incoming->frame.can_id, FALSE);
    }
    else
    {
        /* CAN FD のフレームではない */
    }
    if (judged.index < BSW_MAX_MESSAGES)
    {
        judged.verdict = JudgeKnown(&incoming->frame, &judged);
    }
    else
    {
        /* 受け取るメッセージではない */
    }
    result = judged;
    judged = NoJudgement;
    return result;
}

uint8_t Fuzz_IsOnlyKeyOld(uint8_t index, const uint8_t *frame)
{
    static uint8_t payload[BSW_MAX_PAYLOAD];
    const FuzzSetup *setup;
    const Model *model;
    SealInput with;
    uint8_t result;

    if (frame != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    setup = Fuzz_GetSetup();
    model = Fuzz_GetModel();
    if ((Bsw_Messages[index].keyId == setup->unlockKeyId) && (model->keyChanges > NONE))
    {
        result = TRUE;
    }
    else
    {
        result = FALSE;
    }
    if (result == TRUE)
    {
        with = SealingOf(index);
        with.cipher = model->previousKey;
        result = Fuzz_Unseal(with, frame, payload);
    }
    else
    {
        /* 替わらない鍵か、まだ替えていない */
    }
    explicit_bzero(payload, BSW_MAX_PAYLOAD);
    return result;
}

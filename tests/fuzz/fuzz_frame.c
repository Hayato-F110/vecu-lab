/* 届くフレームの用意（作る・壊す・送り直す・取っておく）と、処理が終わったフレームの照らし合わせ */
#include <stdio.h>
#include <string.h>

#include "fuzz_check.h"

#define ID_BYTES (4U)
#define NEXT_MASK (7U)     /* 8回に1回は、同じ周期に次のフレームも届く */
#define SHORT_LENGTH (32U) /* 正しい全長の、短いほう */
#define LONG_LENGTH (48U)  /* 長いほう */
#define FRAME_FORMAT ("frame id=0x%x len=%u verdict=%u\n")
#define KNOWN_ID_BELOW (192U)  /* 選ぶ1バイトが、これより小さければ、設定にある ID */
#define ANY_LENGTH_FROM (128U) /* 1バイトが、ここからなら、でたらめな長さ */
#define ANY_SIZE_FROM (240U)   /* ここからなら、フレームの大きさも、でたらめにする */

static uint32_t RawId(void);
static uint8_t RawLength(uint8_t shape);
static void RawFrame(IncomingFrame *incoming);
static void Replay(IncomingFrame *incoming);
static void Unstash(IncomingFrame *incoming);
static uint8_t FillFrame(uint8_t op, IncomingFrame *incoming);
static void TraceFrame(FuzzVerdict verdict);

/* 送らずに取っておいたフレーム（止めておく攻撃） */
static struct canfd_frame Stash[SLOTS];
static uint8_t StashValid[SLOTS];
static uint32_t StashCount;

static const Judgement NoJudgement = {.index = 0U};

static const IncomingFrame NoFrame = {.size = 0};

void Fuzz_ForgetStash(void)
{
    StashCount = 0U;
}

static uint32_t RawId(void)
{
    uint32_t canId;
    uint8_t choice;

    choice = Fuzz_TakeByte();
    if (choice < KNOWN_ID_BELOW)
    {
        choice = Fuzz_Pick(choice, Bsw_Ecu.messageCount);
        canId = Bsw_Messages[choice].canId;
    }
    else
    {
        canId = (uint32_t)Fuzz_TakeNumber(ID_BYTES);
    }
    return canId;
}

static uint8_t RawLength(uint8_t shape)
{
    uint8_t length;
    uint8_t odd;

    odd = shape & 1U;
    if (shape >= ANY_LENGTH_FROM)
    {
        length = Fuzz_TakeByte();
    }
    else if (odd == NO_BITS)
    {
        length = SHORT_LENGTH;
    }
    else
    {
        length = LONG_LENGTH;
    }
    return length;
}

static void RawFrame(IncomingFrame *incoming)
{
    uint32_t i;
    uint32_t length;
    uint8_t sizes;
    uint8_t shape;

    if (incoming != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    shape = Fuzz_TakeByte();
    incoming->frame.can_id = RawId();
    incoming->frame.len = RawLength(shape);
    if (shape >= ANY_SIZE_FROM)
    {
        sizes = (uint8_t)(CANFD_MTU + 1U);
        incoming->size = Fuzz_TakePick(sizes);
    }
    else
    {
        /* CAN FD のフレームの大きさ */
    }
    length = Fuzz_Min(incoming->frame.len, CANFD_MAX_DLEN);
    for (i = 0U; i < length; i++)
    {
        incoming->frame.data[i] = Fuzz_TakeByte();
    }
}

void Fuzz_StashFrame(void)
{
    static IncomingFrame made;
    Judgement judged;
    size_t length;
    uint32_t mask;
    uint32_t slot;

    length = sizeof(made);
    explicit_bzero(&made, length);
    made.size = CANFD_MTU;
    Fuzz_BuildFrame(&made);
    mask = SLOTS - 1U; /* SLOTS は2の累乗 */
    slot = StashCount & mask;
    judged = Fuzz_Judge(&made);
    Stash[slot] = made.frame;
    if (judged.verdict == ACCEPT)
    {
        StashValid[slot] = TRUE;
    }
    else
    {
        StashValid[slot] = FALSE;
    }
    StashCount = Fuzz_Next(StashCount);
    made = NoFrame;
}

/* 通ったフレームの、送り直し */
static void Replay(IncomingFrame *incoming)
{
    const Model *model;
    uint8_t kept;
    uint8_t slot;

    if (incoming != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    model = Fuzz_GetModel();
    kept = (uint8_t)Fuzz_Min(model->acceptedCount, SLOTS);
    slot = Fuzz_TakePick(kept);
    incoming->frame = model->accepted[slot];
    incoming->origin = FROM_REPLAY;
}

/* 取っておいたフレームを、いま流す */
static void Unstash(IncomingFrame *incoming)
{
    uint8_t kept;
    uint8_t slot;

    if (incoming != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    kept = (uint8_t)Fuzz_Min(StashCount, SLOTS);
    slot = Fuzz_TakePick(kept);
    incoming->frame = Stash[slot];
    incoming->wasValid = StashValid[slot];
    incoming->origin = FROM_STASH;
}

/* 操作のとおりに作る。フレームの操作でないか、使えるフレームがなければ FALSE */
static uint8_t FillFrame(uint8_t op, IncomingFrame *incoming)
{
    const Model *model;
    uint8_t made;

    model = Fuzz_GetModel();
    made = TRUE;
    if (incoming == NULL)
    {
        Fuzz_Require(FALSE);
    }
    else if (op == OP_RAW)
    {
        RawFrame(incoming);
    }
    else if (op <= OP_BUILD_LAST)
    {
        Fuzz_BuildFrame(incoming);
    }
    else if (op == OP_BREAK)
    {
        Fuzz_BuildFrame(incoming);
        Fuzz_BreakFrame(incoming);
    }
    else if ((op == OP_REPLAY) && (model->acceptedCount > NONE))
    {
        Replay(incoming);
    }
    else if ((op == OP_UNSTASH) && (StashCount > NONE))
    {
        Unstash(incoming);
    }
    else
    {
        made = FALSE;
    }
    return made;
}

uint8_t Fuzz_MakeFrame(uint8_t op)
{
    Flow *flow;
    size_t length;
    uint8_t choice;
    uint8_t next;
    uint8_t made;

    flow = Fuzz_EditFlow();
    length = sizeof(flow->current);
    explicit_bzero(&flow->current, length);
    flow->current.size = CANFD_MTU;
    made = FillFrame(op, &flow->current);
    if (made == TRUE)
    {
        choice = Fuzz_TakeByte();
        flow->current.failure = choice;
        next = choice & NEXT_MASK;
        if (next == NEXT_MASK)
        {
            flow->hasNext = TRUE;
        }
        else
        {
            flow->hasNext = FALSE;
        }
        Fuzz_CountFrame();
    }
    else
    {
        /* フレームは届かない */
    }
    return made;
}

static void TraceFrame(FuzzVerdict verdict)
{
    const FuzzSetup *setup;
    const Flow *flow;

    setup = Fuzz_GetSetup();
    flow = Fuzz_GetFlow();
    if (setup->isTracing == TRUE)
    {
        /* 表示だけなので、書けたかは見ない */
        (void)fprintf(stderr, FRAME_FORMAT, flow->current.frame.can_id, flow->current.frame.len,
                      (uint32_t)verdict);
    }
    else
    {
        /* 表示しない */
    }
}

void Fuzz_FinishFrame(void)
{
    static Judgement judged;
    const Flow *flow;
    World *world;

    flow = Fuzz_GetFlow();
    world = Fuzz_EditWorld();
    if (world->inFlight == TRUE)
    {
        judged = Fuzz_Judge(&flow->current);
        world->inFlight = FALSE;
        TraceFrame(judged.verdict);
        Fuzz_RecordArrival(&judged);
        Fuzz_CheckBefore(judged);
        Fuzz_ExpectFrame(&flow->current, judged);
        Fuzz_CheckAfter();
    }
    else
    {
        /* 処理しているフレームはない */
    }
    judged = NoJudgement;
}

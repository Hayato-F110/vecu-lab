/* 届くフレームの用意（作る・壊す・送り直す・取っておく）と、処理が終わったフレームの照らし合わせ */
#include <stdio.h>
#include <string.h>

#include "fuzz_check.h"

#define INCOMING_SIZE (88U)
#define SLOT_MASK (7U) /* SLOTS は2の累乗 */
#define ID_BYTES (4U)
#define SIZES (73U)
#define NEXT_MASK (7U)     /* 8回に1回は、同じ周期に次のフレームも届く */
#define SHORT_LENGTH (32U) /* 正しい全長の、短いほう */
#define LONG_LENGTH (48U)  /* 長いほう */

_Static_assert(INCOMING_SIZE == (sizeof(IncomingFrame)), "INCOMING_SIZE の値");
_Static_assert(SLOT_MASK == (SLOTS - 1U), "SLOT_MASK の値");
_Static_assert(SIZES == (CANFD_MTU + 1U), "SIZES の値");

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

void Fuzz_ForgetStash(void)
{
    StashCount = 0U;
}

static uint32_t RawId(void)
{
    uint32_t canId;
    uint8_t choice;

    choice = Fuzz_TakeByte();
    if (choice < 192U)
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
    if (shape >= 128U)
    {
        length = Fuzz_TakeByte();
    }
    else if (odd == 0U)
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
    uint8_t shape;
    uint8_t given;

    if (incoming != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
    shape = Fuzz_TakeByte();
    incoming->frame.can_id = RawId();
    incoming->frame.len = RawLength(shape);
    if (shape >= 240U)
    {
        incoming->size = Fuzz_TakePick(SIZES);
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
    uint32_t slot;

    (void)memset(&made, 0, INCOMING_SIZE);
    made.size = FRAME_SIZE;
    Fuzz_BuildFrame(&made);
    slot = StashCount & SLOT_MASK;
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
}

/* 通ったフレームの、送り直し */
static void Replay(IncomingFrame *incoming)
{
    const Model *model;
    uint8_t kept;
    uint8_t slot;
    uint8_t given;

    if (incoming != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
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
    uint8_t given;

    if (incoming != NULL)
    {
        given = TRUE;
    }
    else
    {
        given = FALSE;
    }
    Fuzz_Require(given);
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
    uint8_t replays;
    uint8_t unstashes;

    model = Fuzz_GetModel();
    if ((op == OP_REPLAY) && (model->acceptedCount > 0U))
    {
        replays = TRUE;
    }
    else
    {
        replays = FALSE;
    }
    if ((op == OP_UNSTASH) && (StashCount > 0U))
    {
        unstashes = TRUE;
    }
    else
    {
        unstashes = FALSE;
    }
    if (incoming != NULL)
    {
        made = TRUE;
    }
    else
    {
        made = FALSE;
    }
    Fuzz_Require(made);
    if (op == OP_RAW)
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
    else if (replays == TRUE)
    {
        Replay(incoming);
    }
    else if (unstashes == TRUE)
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
    uint8_t choice;
    uint8_t made;

    flow = Fuzz_EditFlow();
    (void)memset(&flow->current, 0, INCOMING_SIZE);
    flow->current.size = FRAME_SIZE;
    made = FillFrame(op, &flow->current);
    if (made == TRUE)
    {
        choice = Fuzz_TakeByte();
        flow->current.failure = choice;
        flow->hasNext = ((choice & NEXT_MASK) == NEXT_MASK);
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
        (void)fprintf(stderr, "frame id=0x%x len=%u verdict=%u\n", flow->current.frame.can_id,
                      flow->current.frame.len, (uint32_t)verdict);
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
}

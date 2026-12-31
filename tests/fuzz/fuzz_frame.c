/* 届くフレームの用意（作る・壊す・送り直す・取っておく）と、処理が終わったフレームの照らし合わせ */
#include <stdio.h>
#include <string.h>

#include "fuzz_check.h"

#define INCOMING_SIZE (sizeof(IncomingFrame))
#define SLOT_MASK (SLOTS - 1U) /* SLOTS は2の累乗 */
#define ID_BYTES (4U)
#define SIZES (CANFD_MTU + 1U)
#define NEXT_MASK (7U)     /* 8回に1回は、同じ周期に次のフレームも届く */
#define SHORT_LENGTH (32U) /* 正しい全長の、短いほう */
#define LONG_LENGTH (48U)  /* 長いほう */

/* 送らずに取っておいたフレーム（止めておく攻撃） */
static struct canfd_frame Stash[SLOTS];
static bool StashValid[SLOTS];
static uint32_t StashCount;

static uint32_t RawId(void);
static uint8_t RawLength(uint8_t shape);
static void RawFrame(IncomingFrame *incoming);
static void Replay(IncomingFrame *incoming);
static void Unstash(IncomingFrame *incoming);
static bool FillFrame(uint8_t op, IncomingFrame *incoming);
static void TraceFrame(FuzzVerdict verdict);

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
    bool given;

    given = (incoming != NULL);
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
    StashValid[slot] = (judged.verdict == ACCEPT);
    StashCount = Fuzz_Next(StashCount);
}

/* 通ったフレームの、送り直し */
static void Replay(IncomingFrame *incoming)
{
    const Model *model;
    uint8_t kept;
    uint8_t slot;
    bool given;

    given = (incoming != NULL);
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
    bool given;

    given = (incoming != NULL);
    Fuzz_Require(given);
    kept = (uint8_t)Fuzz_Min(StashCount, SLOTS);
    slot = Fuzz_TakePick(kept);
    incoming->frame = Stash[slot];
    incoming->wasValid = StashValid[slot];
    incoming->origin = FROM_STASH;
}

/* 操作のとおりに作る。フレームの操作でないか、使えるフレームがなければ false */
static bool FillFrame(uint8_t op, IncomingFrame *incoming)
{
    const Model *model;
    bool made;
    bool replays;
    bool unstashes;

    model = Fuzz_GetModel();
    replays = (op == OP_REPLAY) && (model->acceptedCount > 0U);
    unstashes = (op == OP_UNSTASH) && (StashCount > 0U);
    made = (incoming != NULL);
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
    else if (replays == true)
    {
        Replay(incoming);
    }
    else if (unstashes == true)
    {
        Unstash(incoming);
    }
    else
    {
        made = false;
    }
    return made;
}

bool Fuzz_MakeFrame(uint8_t op)
{
    Flow *flow;
    uint8_t choice;
    bool made;

    flow = Fuzz_EditFlow();
    (void)memset(&flow->current, 0, INCOMING_SIZE);
    flow->current.size = FRAME_SIZE;
    made = FillFrame(op, &flow->current);
    if (made == true)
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
    if (setup->isTracing == true)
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
    if (world->inFlight == true)
    {
        judged = Fuzz_Judge(&flow->current);
        world->inFlight = false;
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

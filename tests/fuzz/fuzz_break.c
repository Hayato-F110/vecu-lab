/* 届くフレームの、ID・長さ・中身のどれかを壊す */
#include "fuzz.h"

#define BREAK_MASK (7U) /* 壊し方は8通り */
#define BREAK_SIZE (4U)
#define BREAK_BIT_SHIFT (5U)

static void BreakId(struct canfd_frame *frame, uint8_t value);
static uint32_t BrokenSize(uint8_t value);
static void BreakInside(struct canfd_frame *frame, uint8_t choice, uint8_t value);

/* CAN ID に、2種類の印のどちらかを付ける */
static void BreakId(struct canfd_frame *frame, uint8_t value)
{
    uint32_t mark;
    uint8_t odd;

    if (frame != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    mark = CAN_ERR_FLAG;
    odd = value & 1U;
    if (odd == NO_BITS)
    {
        mark = CAN_RTR_FLAG;
    }
    else
    {
        /* 誤りの印 */
    }
    frame->can_id |= mark;
}

/* CAN FD でない短いフレームか、途中で切れた長さ */
static uint32_t BrokenSize(uint8_t value)
{
    uint32_t size;
    uint8_t sizes;
    uint8_t kind;

    sizes = (uint8_t)(CANFD_MTU + 1U);
    size = Fuzz_Pick(value, sizes);
    kind = value & 3U;
    if (kind == NO_BITS)
    {
        size = CAN_MTU;
    }
    else
    {
        /* 途中で切れた長さ */
    }
    return size;
}

/* フレームの中の1か所を壊す */
static void BreakInside(struct canfd_frame *frame, uint8_t choice, uint8_t value)
{
    uint8_t at;

    if (frame != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    switch (choice & BREAK_MASK)
    {
        case 0U:
            frame->len = value; /* 長さの欄だけを変える */
            break;
        case 1U:
            frame->can_id |= CAN_EFF_FLAG;
            break;
        case 2U:
            BreakId(frame, value);
            break;
        case 3U:
            at = Fuzz_Pick(value, Bsw_Ecu.messageCount);
            frame->can_id = Bsw_Messages[at].canId;
            break;
        default:
            at = (uint8_t)(value & (CANFD_MAX_DLEN - 1U)); /* 中身の長さは2の累乗 */
            frame->data[at] ^= (uint8_t)(1U << (choice >> BREAK_BIT_SHIFT));
            break;
    }
}

void Fuzz_BreakFrame(IncomingFrame *incoming)
{
    uint8_t choice;
    uint8_t value;
    uint8_t how;

    if (incoming != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    choice = Fuzz_TakeByte();
    value = Fuzz_TakeByte();
    how = choice & BREAK_MASK;
    if (how == BREAK_SIZE)
    {
        incoming->size = BrokenSize(value);
    }
    else
    {
        BreakInside(&incoming->frame, choice, value);
    }
}

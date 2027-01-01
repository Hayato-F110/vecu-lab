/* カウンターの保存を待つフレームの、届いた順の列。持つのは番号だけで、中身は SecPdu_Held.c が持つ */
#include "SecPdu_Queue.h"

#include "Bsw_Cfg.h"

#define NO_FRAME (0U)
#define FIRST_AT (0U)

static uint8_t Order[BSW_MAX_MESSAGES]; /* メッセージの番号を、届いた順に並べる */
static uint8_t Count;

void SecPduQueue_Init(void)
{
    Count = 0U;
}

void SecPduQueue_Add(uint8_t messageIndex)
{
    if (Count < BSW_MAX_MESSAGES)
    {
        Order[Count] = messageIndex;
        Count++;
    }
    else
    {
        /* 起きない。メッセージごとに1つまでで、表の大きさは SecPdu_Init で確かめた */
    }
}

uint8_t SecPduQueue_IsEmpty(void)
{
    uint8_t empty;

    if (Count == NO_FRAME)
    {
        empty = TRUE;
    }
    else
    {
        empty = FALSE;
    }
    return empty;
}

uint8_t SecPduQueue_GetFirst(void)
{
    uint8_t first;

    first = Order[FIRST_AT];
    return first;
}

/* 後ろの番号を1つずつ前へ写し、写した数を新しい数にする */
void SecPduQueue_RemoveFirst(void)
{
    uint8_t i;
    uint8_t moved;

    moved = 0U;
    for (i = 1U; i < Count; i++)
    {
        Order[i - 1U] = Order[i];
        moved = i;
    }
    Count = moved;
}

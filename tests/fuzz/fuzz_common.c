/* 共通：起きたことと、起きるはずのことの記録、数と値の助け */
#include <stdlib.h>
#include <string.h>

#include "fuzz.h"

#define KIND_SHIFT (32U)
#define PICK_BITS (8U)             /* Fuzz_Pick が扱う値の幅 */
#define FNV_PRIME (0x100000001B3U) /* FNV-1a の決まりの素数（64 ビット） */
/* SplitMix64（公開された、簡単な乱数の作り方）の決まりの値。散らばればよいので、最後の1段は省いた */
#define SPLIT_STEP (0x9E3779B97F4A7C15U)
#define SPLIT_MULTIPLIER (0xBF58476D1CE4E5B9U)
#define SPLIT_SHIFT_1 (30U)
#define SPLIT_SHIFT_2 (27U)
#define SPLIT_SHIFT_3 (24U)
#define ZERO_BYTE (0U)

static Item *Add(ItemList *list, ItemKind kind);

static ItemList Actual;
static ItemList Expected;

ItemList *Fuzz_Actual(void)
{
    ItemList *place;

    place = &Actual;
    return place;
}

ItemList *Fuzz_Expected(void)
{
    ItemList *place;

    place = &Expected;
    return place;
}

void Fuzz_ClearItems(void)
{
    Actual.count = 0U;
    Expected.count = 0U;
}

static Item *Add(ItemList *list, ItemKind kind)
{
    Item *item;
    size_t length;
    uint32_t last;
    uint32_t at;

    if (list != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    last = MAX_ITEMS - 1U;
    at = Fuzz_Min(list->count, last);
    item = &list->items[at];
    list->count = Fuzz_Next(list->count);
    length = sizeof(*item);
    explicit_bzero(item, length);
    item->kind = kind;
    item->ok = TRUE;
    item->event = "";
    item->source = "";
    return item;
}

Item *Fuzz_AddActual(ItemKind kind)
{
    Item *item;

    item = Add(&Actual, kind);
    return item;
}

Item *Fuzz_AddExpected(ItemKind kind)
{
    Item *item;

    item = Add(&Expected, kind);
    return item;
}

void Fuzz_Require(uint8_t ok)
{
    if (ok == FALSE)
    {
        abort();
    }
    else
    {
        /* 正しく呼ばれた */
    }
}

uint32_t Fuzz_Min(uint32_t a, uint32_t b)
{
    uint32_t least;

    least = b;
    if (a < b)
    {
        least = a;
    }
    else
    {
        /* b のほうが小さいか、同じ */
    }
    return least;
}

uint32_t Fuzz_Next(uint32_t value)
{
    uint32_t next;

    next = value;
    if (next < UINT32_MAX)
    {
        next++;
    }
    else
    {
        /* 一周させない */
    }
    return next;
}

/* 余りを出す。上の桁から順に、value を超えない分だけ足していく（割り算の筆算と同じ） */
uint8_t Fuzz_Pick(uint8_t value, uint8_t count)
{
    uint8_t result;
    uint32_t i;
    uint32_t taken;
    uint32_t next;

    if (count > NONE)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    taken = 0U;
    for (i = 0U; i < PICK_BITS; i++)
    {
        next = taken + ((uint32_t)count << (PICK_BITS - 1U - i));
        if (next <= value)
        {
            taken = next;
        }
        else
        {
            /* 足すと value を超える */
        }
    }
    result = (uint8_t)(value - taken);
    return result;
}

uint64_t Fuzz_Mix(uint64_t digest, uint64_t value)
{
    uint64_t result;

    result = (digest ^ value) * FNV_PRIME;
    return result;
}

uint64_t Fuzz_Seed(uint32_t kind, uint32_t number)
{
    uint64_t seed;

    seed = ((uint64_t)kind << KIND_SHIFT) | number;
    return seed;
}

void Fuzz_Derive(uint8_t *out, uint32_t length, uint64_t seed)
{
    uint32_t i;
    uint64_t state;
    uint64_t mixed;

    if (out != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    state = seed;
    for (i = 0U; i < length; i++)
    {
        state = state + SPLIT_STEP; /* 一周してよい */
        mixed = (state ^ (state >> SPLIT_SHIFT_1)) * SPLIT_MULTIPLIER;
        mixed ^= mixed >> SPLIT_SHIFT_2;
        out[i] = (uint8_t)(mixed >> SPLIT_SHIFT_3);
    }
}

void Fuzz_PutNumber(uint8_t *out, uint64_t value, uint32_t length)
{
    uint32_t i;

    if (out != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    for (i = 0U; i < length; i++)
    {
        out[i] = (uint8_t)(value >> (BITS_PER_BYTE * (length - 1U - i)));
    }
}

uint64_t Fuzz_GetNumber(const uint8_t *in, uint32_t length)
{
    uint32_t i;
    uint64_t value;

    if (in != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    value = 0U;
    for (i = 0U; i < length; i++)
    {
        value = (value << BITS_PER_BYTE) | in[i];
    }
    return value;
}

uint8_t Fuzz_IsZero(const uint8_t *data, uint32_t length)
{
    uint32_t i;
    uint8_t zero;

    if (data != NULL)
    {
        /* 正しく呼ばれた */
    }
    else
    {
        Fuzz_Require(FALSE);
    }
    zero = TRUE;
    for (i = 0U; i < length; i++)
    {
        if ((zero == TRUE) && (data[i] == ZERO_BYTE))
        {
            zero = TRUE;
        }
        else
        {
            zero = FALSE;
        }
    }
    return zero;
}

/* C と Rust の解析の結果の比較と、比べるフレームの置き場 */
#include "rust_parse.h"

#include <sanitizer/asan_interface.h>
#include <stdlib.h>
#include <string.h>

#define FENCE (64U)    /* 前後の、読めない所の長さ */
#define LONGEST (128U) /* フレームの長さは、ここまで */
#define GRAIN (8U)     /* ASan が印を付ける単位。始まりをそろえると、前も後ろも1バイトずつ見分けられる */

uint8_t RustParse_IsSame(SecPdu_ParseResult c, SecPdu_ParseResult rust)
{
    uint8_t same;

    if ((c.status == rust.status) && (c.messageIndex == rust.messageIndex) && (c.counter == rust.counter))
    {
        same = TRUE;
    }
    else
    {
        same = FALSE;
    }
    return same;
}

const uint8_t *RustParse_Fence(const uint8_t *data, uint32_t given, uint32_t length)
{
    static _Alignas(GRAIN) uint8_t space[FENCE + LONGEST + FENCE];
    const uint8_t *start;
    uint32_t whole;
    uint32_t end;
    uint32_t rest;
    uint8_t ok;

    if ((data != NULL) && (given <= length) && (length <= LONGEST))
    {
        ok = TRUE;
    }
    else
    {
        ok = FALSE;
    }
    if (ok == FALSE)
    {
        abort(); /* 試験の側の誤り */
    }
    else
    {
        /* 正しく呼ばれた */
    }
    end = FENCE + length;
    whole = (uint32_t)sizeof(space);
    rest = whole - end;
    __asan_unpoison_memory_region(space, whole);
    explicit_bzero(space, whole);
    (void)memcpy(&space[FENCE], data, given);
    __asan_poison_memory_region(space, FENCE);
    __asan_poison_memory_region(&space[end], rest);
    start = &space[FENCE];
    return start;
}

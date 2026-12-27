/* 全層で使う型（bool・uint8_t など）と戻り値、1バイトを扱う定数。
 * IWYU pragma: export
 * は、取り込んだ側へ型を渡すという印（エディターの「使っていないヘッダー」の知らせを止める） */
#ifndef STD_TYPES_H
#define STD_TYPES_H

#include <stdbool.h> /* IWYU pragma: export */
#include <stdint.h>  /* IWYU pragma: export */

typedef uint8_t Std_ReturnType;

#define E_OK ((Std_ReturnType)0U)
#define E_NOT_OK ((Std_ReturnType)1U)
#define E_NO_DATA ((Std_ReturnType)2U)

#define BITS_PER_BYTE (8U)
#define BYTE_MASK (0xFFU)

#endif

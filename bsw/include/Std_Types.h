/* 全層で使う型（uint8_t など）と戻り値、はい・いいえの値、1バイトを扱う定数 */
#ifndef STD_TYPES_H
#define STD_TYPES_H

#include <stdint.h>

#define E_OK ((Std_ReturnType)0U)
#define E_NOT_OK ((Std_ReturnType)1U)
#define E_NO_DATA ((Std_ReturnType)2U)

/* uint8_t に入れる、はい・いいえ。ほかの値は入れない */
#define TRUE ((uint8_t)1U)
#define FALSE ((uint8_t)0U)

#define BITS_PER_BYTE (8U)
#define BYTE_MASK (0xFFU)
#define NO_BITS (0U) /* どのビットも立っていない */

typedef uint8_t Std_ReturnType;

#endif

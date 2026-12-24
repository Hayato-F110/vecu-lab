/* 全層で使う戻り値の型と、1バイトを扱う定数 */
#ifndef STD_TYPES_H
#define STD_TYPES_H

#include <stdint.h>

typedef uint8_t Std_ReturnType;

#define E_OK ((Std_ReturnType)0U)
#define E_NOT_OK ((Std_ReturnType)1U)
#define E_NO_DATA ((Std_ReturnType)2U)

#define BITS_PER_BYTE (8U)
#define BYTE_MASK (0xFFU)

#endif

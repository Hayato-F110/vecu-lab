/* 全層で使う型（uint8_t など）と戻り値、はい・いいえの値、1バイトを扱う定数 */
#ifndef STD_TYPES_H
#define STD_TYPES_H

#include <stdint.h>

#define E_OK ((Std_ReturnType)0U)
#define E_NOT_OK ((Std_ReturnType)1U)
#define E_NO_DATA ((Std_ReturnType)2U)
/* 設定に report_lost と書いた口を読んだとき。値は「分からない」になっている。番号は AUTOSAR の RTE と同じ */
#define RTE_E_MAX_AGE_EXCEEDED ((Std_ReturnType)64U) /* 前は届いていたが、期限まで届かない */
#define RTE_E_NEVER_RECEIVED ((Std_ReturnType)133U)  /* 起動してから一度も届いていない */

/* uint8_t に入れる、はい・いいえ。ほかの値は入れない */
#define TRUE ((uint8_t)1U)
#define FALSE ((uint8_t)0U)

#define BITS_PER_BYTE (8U)
#define BYTE_MASK (0xFFU)
#define NO_BITS (0U) /* どのビットも立っていない */

typedef uint8_t Std_ReturnType;

#endif

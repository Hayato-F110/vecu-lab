/* 生成した設定の形（中身は Bsw_Cfg.c）。層の順番と、どの部品がどのヘッダーを使ってよいかは
 * config/c_includes.yaml */
#ifndef BSW_CFG_H
#define BSW_CFG_H

#include "Std_Types.h"

#define BSW_MAX_MESSAGES (8U)
#define BSW_MAX_PAYLOAD (40U)

/* BSW の中での役割。問い（チャレンジ・レスポンス）は、START → CHALLENGE → COMMAND の順に流れる */
typedef enum
{
    BSW_ROLE_PLAIN = 0, /* 役割なし（鍵の更新の返事も、送るだけなのでここ） */
    BSW_ROLE_COMMAND,   /* 問いを認証の計算に含める、守りたい要求 */
    BSW_ROLE_START,     /* 要求の送り手 → 受け手：問いがほしい */
    BSW_ROLE_CHALLENGE, /* 受け手 → 送り手：問い */
    BSW_ROLE_KEY_UPDATE /* 更新の道具 → ECU：新しい鍵 */
} Bsw_MessageRole;

typedef struct
{
    const char *name;
    uint32_t canId;
    uint16_t dataId;
    uint8_t keyId;
    uint8_t payloadLength;
    uint8_t isTx;
    Bsw_MessageRole role;
    uint8_t commandIndex; /* 以下の4つは、問いの役割だけが使う。組になる3つのメッセージの番号 */
    uint8_t startIndex;
    uint8_t challengeIndex;
    uint32_t timeoutTicks; /* 問いの有効期間（受け手）と、問いを待つ時間（送り手） */
    uint8_t targetKeyId;   /* 以下の2つは、KEY_UPDATE だけが使う。替える鍵の番号 */
    uint8_t statusIndex;   /* 替えたあとに送る返事のメッセージの番号 */
} Bsw_MessageConfig;

/* この ECU に1つだけの値 */
typedef struct
{
    const char *name;
    uint32_t tickMs;
    /* 保存がこれより長くかかったフレームは渡さない。古い車速を、新しい値と信じないため（SWR-024） */
    uint32_t holdLimitTicks;
    /* 開始の合図の保存にこれ以上かかると、返した問いは、相手の期限に間に合わないことがある（SWR-051） */
    uint32_t answerLimitTicks;
    uint8_t messageCount; /* Bsw_Messages の数 */
    uint8_t ioCount;      /* Bsw_IoNames の数 */
    uint8_t taskCount;    /* Os_Tasks の数 */
} Bsw_EcuConfig;

extern const Bsw_EcuConfig Bsw_Ecu;
extern const Bsw_MessageConfig Bsw_Messages[];
extern const char *const Bsw_IoNames[];
extern const uint8_t Bsw_IoKeepsLast[]; /* FALSE の値は、書けなければ捨てる。出し直すかは SWC が決める */

#endif

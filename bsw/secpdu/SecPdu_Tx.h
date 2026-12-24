/* 守られたフレームを送る側。SecPdu.c だけが使う */
#ifndef SECPDU_TX_H
#define SECPDU_TX_H

#include "Bsw.h"

/* 起動のとき、保存してあった値から始める。はじめの予約を保存できなければ E_NOT_OK */
Std_ReturnType SecPduTx_Init(uint8_t messageIndex, uint64_t stored);
/* messageIndex は、自分が送るメッセージであること。challenge は、問いを使わないメッセージでは NULL */
Std_ReturnType SecPduTx_Send(uint8_t messageIndex, const uint8_t *payload, const uint8_t *challenge);

#endif

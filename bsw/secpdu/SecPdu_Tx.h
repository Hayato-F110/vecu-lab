/* 守られたフレームを送る側。SecPdu.c だけが使う */
#ifndef SECPDU_TX_H
#define SECPDU_TX_H

#include "SecPdu_Bind.h"
#include "Std_Types.h"

/* 起動のとき、保存してあった値から始める。はじめの予約を保存できなければ E_NOT_OK */
Std_ReturnType SecPduTx_Init(uint8_t messageIndex, uint64_t stored);
/* messageIndex は、自分が送るメッセージであること。fresh.counter は、ここで次の値を入れるので、何でもよい */
Std_ReturnType SecPduTx_Send(uint8_t messageIndex, SecPdu_Freshness fresh, const uint8_t *payload);

#endif

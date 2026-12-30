/* 問い（チャレンジ）のテストの、差し替えと道具。1つのプログラムで送り手（ecu_a）と受け手（ecu_b）の
 * 両方の設定を持ち、フレームを手で受け渡す。暗号と乱数は本物（wolfSSL）、時計・不揮発メモリー・CAN
 * は差し替える */
#ifndef CHALLENGE_BENCH_H
#define CHALLENGE_BENCH_H

#include "Std_Types.h"
#include "exchange.h"

#define CMD_ID (0x120U)
#define START_ID (0x121U)
#define CHALLENGE_ID (0x122U)
#define LENGTH (8U)
/* 送ったフレームの置き場の番号（CAN ID の下の桁） */
#define CMD (0U)
#define START (1U)
#define CHALLENGE (2U)
#define FRAME_LENGTH (32U)
#define TIMEOUT (20U)      /* 200 ms */
#define TIMEOUT_LAST (19U) /* 期限の、1つ前の周期 */

/* 設定の中の、メッセージの番号 */
#define A_CMD (0U)
#define B_CMD (3U)

_Static_assert(LENGTH == (EXCHANGE_LENGTH), "LENGTH の値");
_Static_assert(TIMEOUT_LAST == (TIMEOUT - 1U), "TIMEOUT_LAST の値");

/* 全部を初めの状態に戻し、2つの ECU の設定で起動する */
void Bench_Start(void);

/* 差し替えた部品の、次からの結果 */
void Bench_SetTransmitResult(Std_ReturnType result);
void Bench_SetWriteResult(Std_ReturnType result);
void Bench_SetRteResult(Std_ReturnType result);
void Bench_SetRandomFails(uint8_t fails);

/* 起きたこと */
uint32_t Bench_Deliveries(void);
void Bench_ClearDeliveries(void);
uint32_t Bench_Events(void);
const char *Bench_LastEvent(void);
uint32_t Bench_SentCount(uint8_t kind);
const uint8_t *Bench_Sent(uint8_t kind); /* 最後に送ったフレーム */

/* 時計だけを動かす。Advance は、周期の処理も動かす */
void Bench_MoveClock(uint32_t ticks);
void Advance(uint32_t ticks);

/* 次のカウンターで、問いを使わないフレームを作る */
void Craft(uint8_t *frame, uint32_t id, const uint8_t *payload);
/* 問いを使った解錠の要求を、カウンターを決めて作る */
void CraftCommand(uint8_t *frame, uint64_t counter, const uint8_t *challenge);
void Receive(uint32_t id, const uint8_t *frame);
/* ecu_b に開始の合図を送り、返ってきた問いを読む */
void RequestChallenge(uint8_t *challenge);
void Command(const uint8_t *challenge);
void CommandWithoutChallenge(void);
void AssertRejected(const char *event);
void AssertStillUnlocks(void);
void Press(void);
void Answer(void);

extern const uint8_t Bench_Unlock[LENGTH]; /* 解錠の要求 */
extern const uint8_t Bench_Zero[LENGTH];

#endif

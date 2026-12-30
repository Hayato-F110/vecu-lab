/* 保存を待つフレーム（SWR-024 など）のテストの、差し替えと道具。保存がいつ終わるかを、テストが決める。
 * 暗号は本物（wolfSSL）、時計・不揮発メモリー・CAN は差し替える */
#ifndef HELD_BENCH_H
#define HELD_BENCH_H

#include "Std_Types.h"
#include "exchange.h"

#define OLD_FILL (0x11) /* 始めの解錠用の鍵の、どのバイトも同じ値（0x10 + 鍵の番号） */
#define NEW_FILL (0x77) /* 更新で届く鍵の、どのバイトも同じ値 */
#define UNLOCK_KEY (1U)
#define LENGTH (8U)
#define UPDATE_FRAME (48U)
#define LIMIT (20U) /* 200 ms */

/* 設定の中の、メッセージの番号 */
#define B_CMD (0U)
#define B_START (1U)
#define B_CHALLENGE (2U)
#define UPDATE (3U)
#define SPEED (4U)
#define A_CMD (5U)
#define A_START (6U)
#define A_CHALLENGE (7U)
#define MESSAGES (8U)

_Static_assert(UNLOCK_KEY == (EXCHANGE_KEY), "UNLOCK_KEY の値");
_Static_assert(LENGTH == (EXCHANGE_LENGTH), "LENGTH の値");

typedef struct
{
    uint8_t data[UPDATE_FRAME];
    uint32_t length;
    uint32_t index;
} TestFrame;

/* CAN の番号か、不揮発メモリーの番号から、メッセージの番号を引く */
uint8_t Bench_IndexOf(uint32_t id);

/* 全部を初めの状態に戻し、起動する。Start は、起動し直すだけ（不揮発メモリーは残る） */
void Bench_Start(void);
void Start(void);

/* 起きたこと */
const char *Bench_Delivered(void); /* 渡した順の、メッセージの頭文字。? は「分からない」にした印 */
const char *Bench_Events(void);
void Bench_ClearEvents(void);
void Bench_ClearDelivered(void);
uint32_t Bench_SentCount(uint8_t index);
const uint8_t *Bench_Sent(uint8_t index); /* 最後に送ったフレーム */
uint8_t Bench_SentByte(uint8_t index, uint32_t at);
/* 不揮発メモリーの、1つのメッセージの分 */
uint64_t Bench_Stored(uint8_t index);
uint64_t Bench_Requested(uint8_t index);
uint32_t Bench_Requests(uint8_t index);
uint8_t Bench_Exists(uint8_t index);
uint8_t Bench_IsBoth(uint8_t index);
uint8_t Bench_IsBusy(uint8_t index);
uint8_t Bench_UnlockKey(void);    /* 今の解錠用の鍵の、始めのバイト */
uint64_t Bench_LastCounter(void); /* 最後に作ったフレームのカウンター */

/* 差し替えた部品の動き */
void Bench_SetWriteFails(uint8_t fails);
void Bench_LoseSave(uint8_t index); /* 途中の保存が、電源と一緒に消えた */
void Bench_MoveClock(uint32_t ticks);
/* 保存を終わらせる。渡すのは、次の周期の SecPdu_MainFunction */
void Complete(uint8_t index, uint8_t ok);
void NextTick(void);

/* 次のカウンターで、問いを使わないフレームを作る */
TestFrame Craft(uint8_t index, const uint8_t *payload);
void Receive(TestFrame frame);
void ReceiveNew(uint8_t index, const uint8_t *payload);
/* 開始の合図を受けさせ、出てきた問いを読む */
void IssueChallenge(uint8_t *challenge);
/* 問いを使った解錠の要求を受けさせる。ReceiveCommand は、問いを出させる所から */
void ReceiveAnswer(const uint8_t *challenge);
void ReceiveCommand(void);
TestFrame CraftUpdate(void);
void ReceiveUpdate(void);
void Press(void);
/* 断ったあとでも、新しい正規の更新・要求は通る */
void ExpectNewUpdatePasses(void);
void AssertStillUnlocks(void);

extern const uint8_t One[LENGTH];
extern const uint8_t Zero[LENGTH];

#endif

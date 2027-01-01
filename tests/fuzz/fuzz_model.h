/* 模型：docs/standard/ から書いた、1つの操作で起きるはずのこと */
#ifndef FUZZ_MODEL_H
#define FUZZ_MODEL_H

#include "Challenge.h"
#include "fuzz.h"

/* 開始の合図・問い・要求の組。要求の番号ごとに1つで、ほかの組に影響しない */
typedef struct
{
    /* 受け手：出した問い */
    uint8_t issued;
    uint32_t issuedTick;
    uint8_t issuedValue[CHALLENGE_LENGTH];
    uint8_t previousValue[CHALLENGE_LENGTH];
    /* 送り手：待っている操作 */
    uint8_t waiting;
    uint8_t arrived; /* 問いは時間内に届いた。保存を待っている */
    uint32_t waitingTick;
    uint8_t waitingPayload[BSW_MAX_PAYLOAD];
} ExchangeState;

/* フレームの判定。模型の状態は変えない */
typedef enum
{
    REJECT_SILENT,
    REJECT_LENGTH,
    REJECT_FRESHNESS,
    REJECT_CHALLENGE,
    REJECT_AUTH,
    ACCEPT,
    NO_FRAME /* フレーム以外の操作 */
} FuzzVerdict;

typedef struct
{
    FuzzVerdict verdict;
    uint8_t index;
    uint64_t counter;
    uint8_t payload[BSW_MAX_PAYLOAD];
} Judgement;

/* 認証に通り、番号の保存を待っているフレーム。届いた順に並べる（SWR-024） */
typedef struct
{
    Judgement judged;
    uint64_t highest; /* 待つ間に捨てたフレームも含めた、いちばん大きい番号 */
    uint32_t tick;    /* 届いた周期 */
    uint32_t delay;   /* 保存が終わるまでの周期 */
    uint32_t waited;  /* 頼んでからの周期 */
    uint8_t motion;   /* 届いた時点の、車の状態 */
    uint8_t fails;
    uint8_t dropped; /* 捨てたフレームの番号だけを保存している */
    uint8_t busyReported;
} PendingFrame;

typedef struct
{
    uint64_t counter[BSW_MAX_MESSAGES];
    uint64_t reserved[BSW_MAX_MESSAGES];
    uint64_t stored[BSW_MAX_MESSAGES];
    uint8_t exists[BSW_MAX_MESSAGES]; /* カウンターのファイルがある */
    uint8_t unlockKey[CSM_KEY_LENGTH];
    uint8_t previousKey[CSM_KEY_LENGTH];
    uint32_t keyChanges;
    uint32_t randomCalls; /* 1周期に2つの問いを作ることがあるので、模型も順番に数える */
    uint8_t motion;       /* SWC が最後に知らせた車の状態 */
    /* 待ってから SWC へ渡す順番が来た、最後の周期。その周期には、鍵の更新を渡さない（SWR-036） */
    uint8_t hasWaited;
    uint32_t waitedTick;
    /* CAN の口 */
    uint8_t open;
    uint8_t readFailed;
    ExchangeState exchange[BSW_MAX_MESSAGES];
    PendingFrame queue[BSW_MAX_MESSAGES];
    uint32_t queueCount;
    uint32_t acceptedCount;
    struct canfd_frame accepted[SLOTS]; /* 再送の攻撃に使う、通ったフレーム */
} Model;

/* フレームの暗号の入力。challenge が NULL なら、問いを認証の計算に含めない。counter は Fuzz_Seal だけが使う
 */
typedef struct
{
    const uint8_t *cipher; /* 鍵 */
    const uint8_t *challenge;
    uint64_t counter;
    uint8_t index;
} SealInput;

/* 送るもの。challenge の NULL は、上と同じ */
typedef struct
{
    const uint8_t *payload;
    const uint8_t *challenge;
    uint8_t index;
} Sending;

/* ---- fuzz_model.c：状態、暗号、送信と保存の決まり ---- */
const Model *Fuzz_GetModel(void);
Model *Fuzz_EditModel(void);
const uint8_t *Fuzz_ModelKey(uint8_t keyId);
void Fuzz_Seal(SealInput with, const uint8_t *payload, uint8_t *frame);
uint8_t Fuzz_Unseal(SealInput with, const uint8_t *frame, uint8_t *payload);
void Fuzz_ExpectEvent(const char *event, const char *source);
/* 起動のとき（その場で終わる保存）。失敗したときの記録は、頼んだ側ごとに違うので、ここでは並べない */
uint8_t Fuzz_ExpectStore(uint8_t index, uint64_t value);
uint8_t Fuzz_ExpectSend(Sending what);
uint8_t Fuzz_IsIssued(uint8_t command);
uint8_t Fuzz_IsWaiting(uint8_t command);
/* 2つの組が同時に生きている場面まで届いたか（組の取り違えは、ここでしか見つからない） */
void Fuzz_SawBothIssued(void);
void Fuzz_SawBothWaiting(void);
void Fuzz_ForgetExchanges(void); /* 全部の組の、問いと待ちを捨てる */
uint8_t Fuzz_IsUpdateValid(const uint8_t *payload);

/* ---- fuzz_judge.c：届いたフレームの判定 ---- */
Judgement Fuzz_Judge(const IncomingFrame *incoming);
/* 断られた理由が、鍵が前のものだったことだけか（前の鍵でなら、開封できるか） */
uint8_t Fuzz_IsOnlyKeyOld(uint8_t index, const uint8_t *frame);

/* ---- fuzz_deliver.c：保存が終わったフレームの受け渡し ---- */
void Fuzz_ExpectDelivery(const PendingFrame *pending);

/* ---- fuzz_queue.c：保存を待つ列 ---- */
const PendingFrame *Fuzz_FindPending(uint8_t index);
PendingFrame *Fuzz_EditPending(uint8_t index);
/* 新しいフレームは、これより大きい番号でなければならない（SWR-012） */
uint64_t Fuzz_LastCounter(uint8_t index);
void Fuzz_SettlePending(PendingFrame pending);
void Fuzz_SettleQueue(void); /* この周期に保存が終わる分を片付ける */
/* 番号の保存を頼み、列の最後に並べる。dropped は、捨てたフレームの番号だけの保存 */
void Fuzz_ExpectHold(Judgement judged, uint8_t dropped);
void Fuzz_DropNewer(Judgement judged);

/* ---- fuzz_drain.c：列から取り出して片付ける ---- */
/* 保存が終わった分を、届いた順に片付ける。先頭が終わっていなければ、後ろも待つ */
void Fuzz_ExpectDrain(void);
void Fuzz_ExpectReplaced(uint8_t keyId);

/* ---- fuzz_arrive.c：フレームが届いたとき ---- */
void Fuzz_ExpectFrame(const IncomingFrame *incoming, Judgement judged);

#endif

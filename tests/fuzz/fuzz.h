/* fuzz_rx.c と、代役・模型・照らし合わせが共有する約束。実体は、それぞれの .c にある */
#ifndef FUZZ_H
#define FUZZ_H

#include <linux/can.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

#include "Bsw_Cfg.h"
#include "Challenge.h"
#include "Csm_Types.h"
#include "NvM.h"
#include "SecPdu_Parse.h"
#include "Std_Types.h"
#include "fuzz_swc.h"

#define MAX_OPS (48U)   /* CanIf が1周期に読む上限（64）より小さくする */
#define MAX_ITEMS (32U) /* 周期の始めに、待っていた分がまとめて渡ることがある */
#define MAX_NONCES (128U)
#define SLOTS (8U)
#define RERUN_EVERY (16U)
#define FAKE_SOCKET (1000)
#define COUNTER_RESERVE (1024U)
#define INTERFACE "fuzz0"
/* フレームの形（docs/standard/02-requirements.md）：[カウンター][暗号文][認証タグ]。ECU の定数は使わない */
#define COUNTER_BYTES (8U)
#define TAG_BYTES (16U)
/* 鍵の更新の中身：[替える鍵の番号 1][0 が7つ][新しい鍵 16] */
#define UPDATE_ZEROS_AT (1U)
#define UPDATE_ZEROS (7U)
#define UPDATE_KEY_AT (8U)
#define DIGEST_START (0xCBF29CE484222325U) /* 要約（ハッシュ）の始めの値。方式は FNV-1a の 64 ビット */
#define HOLD_CYCLES (20U)                  /* 200 ms。これ以上待った分は渡さない（SWR-024） */
#define SPEED_CYCLES (50U)                 /* 500 ms。渡した車速を使ってよい時間（SWR-042） */

typedef enum
{
    ITEM_EVENT,   /* Dem_Report */
    ITEM_COUNTER, /* カウンターの保存の頼み。length は、両方の欄に書くなら 1 */
    ITEM_KEY,     /* 鍵の保存 */
    ITEM_RTE,     /* SWC への受け渡し */
    ITEM_LOST,    /* SWC の値を「分からない」にする */
    ITEM_TX       /* 送信 */
} ItemKind;

typedef struct
{
    ItemKind kind;
    bool ok;
    const char *event;
    const char *source;
    uint32_t id; /* data_id・鍵の番号・メッセージの番号・CAN ID */
    uint64_t value;
    uint8_t length;
    uint8_t data[CANFD_MAX_DLEN];
    uint64_t stored; /* そのとき保存ずみだったカウンター（比べない。F-3 で使う） */
} Item;

typedef struct
{
    Item items[MAX_ITEMS];
    uint32_t count;
} ItemList;

enum
{
    KIND_UNLOCK_KEY = 1,
    KIND_UPDATE_KEY,
    KIND_PEER_KEY,
    KIND_NEW_KEY,
    KIND_FILL,
    KIND_RANDOM,
    KIND_SPEED_KEY
};

/* 頼まれた保存。left 周期のあとに終わる */
typedef struct
{
    NvM_Status status;
    uint64_t value;
    uint32_t left;
    bool fails;
    bool own; /* 届いたフレーム自身の番号（捨てたフレームの番号の保存ではない） */
} Save;

/* 開始の合図・問い・要求の組。要求の番号ごとに1つで、ほかの組に影響しない */
typedef struct
{
    /* 受け手：出した問い */
    bool issued;
    uint32_t issuedTick;
    uint8_t issuedValue[CHALLENGE_LENGTH];
    uint8_t previousValue[CHALLENGE_LENGTH];
    /* 送り手：待っている操作 */
    bool waiting;
    bool arrived; /* 問いは時間内に届いた。保存を待っている */
    uint32_t waitingTick;
    uint8_t waitingPayload[BSW_MAX_PAYLOAD];
} Exchange;

typedef struct
{
    uint64_t counter[BSW_MAX_MESSAGES];
    uint64_t reserved[BSW_MAX_MESSAGES];
    uint64_t stored[BSW_MAX_MESSAGES];
    bool exists[BSW_MAX_MESSAGES]; /* カウンターのファイルがある */
    uint8_t unlockKey[CSM_KEY_LENGTH];
    uint8_t previousKey[CSM_KEY_LENGTH];
    uint32_t keyChanges;
    uint32_t randomCalls; /* 1周期に2つの問いを作ることがあるので、模型も順番に数える */
    uint8_t motion;       /* SWC が最後に知らせた車の状態 */
    Exchange exchange[BSW_MAX_MESSAGES];
    /* 待ってから SWC へ渡す順番が来た、最後の周期。その周期には、鍵の更新を渡さない（SWR-036） */
    bool hasWaited;
    uint32_t waitedTick;
    /* CAN の口 */
    bool open;
    bool readFailed;
} Fuzz_ModelState;

typedef struct
{
    uint8_t key[CSM_KEY_LENGTH];
    uint32_t dataId;
    uint64_t counter;
} Nonce;

/* F-8 の見張りが使う、届いた事実。模型の列とは別に持つ */
typedef struct
{
    uint64_t counter;
    uint32_t order; /* 届いた順 */
    uint32_t tick;
    uint8_t value;
    bool failed; /* 自分の番号の保存に失敗した */
} Fact;

typedef struct
{
    Fact items[MAX_OPS + 1U];
    uint32_t count;
} FactList;

/* フレームの判定。模型の状態は変えない */
typedef enum
{
    REJECT_SILENT,
    REJECT_LENGTH,
    REJECT_FRESHNESS,
    REJECT_CHALLENGE,
    REJECT_AUTH,
    ACCEPT
} Verdict;

typedef enum
{
    FROM_INPUT,
    FROM_REPLAY,
    FROM_STASH
} Origin;

typedef struct
{
    struct canfd_frame frame;
    ssize_t size;
    Origin origin;
    uint8_t failure;  /* 処理する間に起こす失敗の種類 */
    bool wasValid;    /* 取っておいたときに流していれば、通っていた */
    bool choseOldKey; /* わざと、前の解錠用の鍵で作った（作ったあとで鍵が替わったものは数えない） */
} Incoming;

typedef struct
{
    Verdict verdict;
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
    uint32_t left;    /* 保存が終わるまでの周期 */
    uint8_t motion;   /* 届いた時点の、車の状態 */
    bool fails;
    bool dropped; /* 捨てたフレームの番号だけを保存している */
    bool keyReplaced;
    bool busyReported;
} Pending;

enum
{
    OP_RAW,
    OP_BUILD_FIRST,
    OP_BUILD_LAST = 6,
    OP_BREAK,
    OP_REPLAY,
    OP_STASH,
    OP_UNSTASH,
    OP_TIME_FIRST,
    OP_TIME_LAST,
    OP_RESTART,
    OP_READ_ERROR,
    OP_KEY,
    OP_MOTION,
    OP_SAVE,
    OP_COUNT
};

extern ItemList Fuzz_Actual;
extern ItemList Fuzz_Expected;
extern size_t Fuzz_InputLeft;
extern uint32_t Fuzz_Tick;
extern uint32_t Fuzz_StartTick;
extern uint32_t Fuzz_RandomCalls;
extern bool Fuzz_FailCounter, Fuzz_FailKey, Fuzz_FailRandom, Fuzz_FailTx;
extern bool Fuzz_HasStored[BSW_MAX_MESSAGES];
extern uint64_t Fuzz_Stored[BSW_MAX_MESSAGES];
extern uint8_t Fuzz_StoredUnlockKey[CSM_KEY_LENGTH];
extern uint8_t Fuzz_UpdateKey[CSM_KEY_LENGTH];
extern uint8_t Fuzz_SpeedKey[CSM_KEY_LENGTH];
extern uint8_t Fuzz_PeerKey[CSM_KEY_LENGTH];
extern Save Fuzz_Saves[BSW_MAX_MESSAGES];
extern uint32_t Fuzz_SaveDelay[BSW_MAX_MESSAGES]; /* 次に頼まれる保存が、終わるまでの周期 */
extern bool Fuzz_SaveFails[BSW_MAX_MESSAGES];
extern uint8_t Fuzz_LateFailure; /* 次の周期の始めに渡すときの、失敗の種類 */
extern bool Fuzz_InFlight;       /* 届いたフレームを、本物が処理している */
/* 起動のときに、設定から決まる番号 */
extern uint8_t Fuzz_Commands[BSW_MAX_MESSAGES]; /* 問いを使う要求（解錠・車速）の番号 */
extern uint8_t Fuzz_CommandCount;
extern uint8_t Fuzz_UpdateIndex;
extern uint8_t Fuzz_UnlockKeyId;
extern uint8_t Fuzz_UpdateKeyId;
extern uint8_t Fuzz_SpeedKeyId;
extern uint8_t Fuzz_SpeedIndex;
extern bool Fuzz_IsSender; /* ecu_a：要求の送り手 */
extern bool Fuzz_UseSwc;   /* ecu_b：代役の SWC が、届いた車速から車の状態を決める */
extern Fuzz_ModelState Fuzz_Model;
extern Nonce Fuzz_Nonces[MAX_NONCES];
extern uint32_t Fuzz_NonceCount;
extern uint64_t Fuzz_InputCount;
extern uint64_t Fuzz_FrameCount;
extern uint64_t Fuzz_Digest;
extern uint64_t Fuzz_InputDigest;
uint64_t Fuzz_Mix(uint64_t digest, uint64_t value); /* 要約に、値を1つ混ぜる */
extern const char *Fuzz_OnlyRule;                   /* 1つの決まりだけを見る（mutate.py が使う） */
extern bool Fuzz_Trace;
extern bool Fuzz_Abandoned;
extern FactList Fuzz_Speeds;
extern FactList Fuzz_Unlocks;
extern FactList Fuzz_Updates;
extern uint32_t Fuzz_ArrivalOrder;
extern uint64_t Fuzz_LastUnlock; /* SWC に渡った、最後の解錠の要求の番号 */
extern uint64_t Fuzz_LastSpeed;  /* SWC に渡った、最後の車速の番号 */
extern Pending Fuzz_Queue[BSW_MAX_MESSAGES];
extern uint32_t Fuzz_QueueCount;
extern struct canfd_frame Fuzz_Accepted[SLOTS];
extern uint32_t Fuzz_AcceptedCount;
extern uint32_t Fuzz_OpsLeft;
extern int Fuzz_ReadError; /* この周期の受信の読み取りの失敗（0 なら、届いていない） */
extern bool Fuzz_HasFirst; /* 周期の最初のフレームを Fuzz_Current に作ってある */
extern bool Fuzz_HasNext;  /* 同じ周期に、次のフレームも届く */
extern Incoming Fuzz_Current;

/* ---- fuzz_common.c ---- */
Item *Fuzz_Add(ItemList *list, ItemKind kind);
/* 試験のための鍵や中身を、番号から作る（値をファイルにも、この文にも書かない） */
void Fuzz_Derive(uint8_t *out, uint32_t length, uint32_t kind, uint32_t number);
void Fuzz_Saw(const char *name);
void Fuzz_PrintSummary(void);
void Fuzz_PrintList(const char *title, const ItemList *list);
void Fuzz_Violation(const char *rule, const char *text);
uint8_t Fuzz_IndexOfDataId(uint32_t dataId);
uint8_t Fuzz_IndexOfCanId(uint32_t canId, bool isTx);
/* 要求・開始の合図・問いの番号から、その組の要求の番号。組に入らないメッセージなら BSW_MAX_MESSAGES */
uint8_t Fuzz_CommandOf(uint8_t index);
bool Fuzz_IsSpeed(uint8_t index);
void Fuzz_PutNumber(uint8_t *out, uint64_t value, uint32_t length);
uint64_t Fuzz_GetNumber(const uint8_t *in, uint32_t length);
bool Fuzz_IsZero(const uint8_t *data, uint32_t length);
const uint8_t *Fuzz_ModelKey(uint8_t keyId);

/* ---- fuzz_fakes.c ---- */
Std_ReturnType Real_Rte_OnMessage(uint8_t messageIndex, const uint8_t *payload);
/* 周期の始め：時間がたった保存を終わらせる */
void Fuzz_AdvanceSaves(void);

/* ---- fuzz_model.c ---- */
void Fuzz_Seal(uint8_t index, const uint8_t *key, uint64_t counter, const uint8_t *challenge,
               const uint8_t *payload, uint8_t *frame);
bool Fuzz_Unseal(uint8_t index, const uint8_t *key, const uint8_t *challenge, const uint8_t *frame,
                 uint8_t *payload);
void Fuzz_ExpectEvent(const char *event, const char *source);
/* 起動のとき（その場で終わる保存）。失敗したときの記録は、頼んだ側ごとに違うので、ここでは並べない */
bool Fuzz_ExpectStore(uint8_t index, uint64_t value);
bool Fuzz_ExpectSend(uint8_t index, const uint8_t *payload, const uint8_t *challenge);
bool Fuzz_IsIssued(uint8_t command);
bool Fuzz_IsWaiting(uint8_t command);
/* 2つの組が同時に生きている場面まで届いたか（組の取り違えは、ここでしか見つからない） */
void Fuzz_SawBoth(bool (*isActive)(uint8_t command), const char *name);
Pending *Fuzz_FindPending(uint8_t index);
/* 新しいフレームは、これより大きい番号でなければならない（SWR-012） */
uint64_t Fuzz_LastCounter(uint8_t index);
Judgement Fuzz_Judge(const Incoming *incoming);
bool Fuzz_IsUpdateValid(const uint8_t *payload);
void Fuzz_SettlePending(const Pending *pending);
/* 保存が終わった分を、届いた順に片付ける。先頭が終わっていなければ、後ろも待つ */
void Fuzz_ExpectDrain(void);
void Fuzz_ExpectFrame(const Incoming *incoming, const Judgement *judged);

/* ---- fuzz_check.c ---- */
void Fuzz_AddFact(FactList *list, const Judgement *judged, bool failed);
void Fuzz_RecordArrival(const Judgement *judged);
/* 番号が counter の要求（なければ、最後に届いた要求）より先に届いた、最新の車速が停車中か。
 * 鍵の更新では、この周期に届いた車速を数えない（SWR-036）。
 * 解錠では、あとに届いて、もう SWC に渡った車速も数える（同じ周期なら新しい車速で決める。SWR-043） */
bool Fuzz_WasStoppedBefore(const FactList *targets, uint64_t counter);
/* 模型を進める前に見る決まり。judged がなければ、フレーム以外の操作 */
void Fuzz_CheckBefore(const Judgement *judged);
void Fuzz_CheckAfter(void);

/* ---- fuzz_frame.c ---- */
/* 前の入力で取っておいたフレームは、忘れる */
void Fuzz_StartInput(const uint8_t *data, size_t size);
void Fuzz_StashFrame(void);
uint8_t Fuzz_TakeByte(void);
void Fuzz_ChooseFailure(uint8_t choice);
/* フレームの操作なら、Fuzz_Current に作って true */
bool Fuzz_MakeFrame(uint8_t op);
void Fuzz_FinishFrame(void);

#endif
